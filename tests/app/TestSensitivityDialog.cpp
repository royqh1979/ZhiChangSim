#include "DiagramItems.h"
#include "DiagramScene.h"
#include "DiagramView.h"
#include "DocumentController.h"
#include "MainWindow.h"
#include "SensitivityDialog.h"
#include "SimulationController.h"

#include <QAction>
#include <QApplication>
#include <QClipboard>
#include <QComboBox>
#include <QImage>
#include <QHeaderView>
#include <QLabel>
#include <QMimeData>
#include <QPushButton>
#include <QSignalSpy>
#include <QTableWidget>
#include <QTimer>
#include <QtTest>

#include <cmath>
#include <memory>

using namespace qds::core;

namespace {

struct WindowModel {
    EntityId stock = 0;
    EntityId flow = 0;
    EntityId rate = 0;
    EntityId output = 0;
};

WindowModel createWindowModel(MainWindow &window, double stop = 2.0)
{
    auto *document = window.findChild<DocumentController *>();
    WindowModel model;
    model.stock = document->createVariable(ElementKind::Stock, QPointF(0.0, 0.0));
    const EntityId cloud = document->createCloud(QPointF(-150.0, 0.0));
    model.flow = document->createFlow(cloud, model.stock);
    model.rate = document->createVariable(ElementKind::Variable, QPointF(0.0, 150.0));
    model.output = document->createVariable(ElementKind::Variable, QPointF(200.0, 0.0));
    document->renameElement(model.stock, "Stock");
    document->renameElement(model.rate, "Rate");
    document->renameElement(model.output, "Output");
    document->setInitialEquation(model.stock, "10");
    document->setEquation(model.flow, "Rate");
    document->setEquation(model.rate, "2");
    if (!document->setModelParameter(model.rate, true))
        return {};
    document->setEquation(model.output, "Stock * Rate");
    document->setSimulationSettings({0.0, stop, 1.0, 1.0});
    return model;
}

void selectWindowTargets(MainWindow &window, const WindowModel &model)
{
    auto *scene = window.findChild<DiagramScene *>();
    scene->clearSelection();
    scene->item(model.output)->setSelected(true);
    scene->item(model.stock)->setSelected(true);
}

void triggerAndAcceptTargets(MainWindow &window)
{
    QTimer::singleShot(0, &window, []() {
        if (auto *dialog = qobject_cast<SensitivityTargetDialog *>(QApplication::activeModalWidget()))
            dialog->accept();
    });
    window.findChild<QAction *>(QStringLiteral("sensitivityAction"))->trigger();
}

QString number(double value)
{
    return QString::number(value, 'g', 12);
}

QRect colorBounds(const QImage &image, const QColor &color)
{
    QRect bounds;
    for (int y = 0; y < image.height(); ++y) {
        for (int x = 0; x < image.width(); ++x) {
            if (image.pixelColor(x, y) == color)
                bounds |= QRect(x, y, 1, 1);
        }
    }
    return bounds;
}

class TestSensitivityDialog : public QObject
{
    Q_OBJECT

private slots:
    void ctrlClickTogglesSelection();
    void targetSelectionAndDisabledReasons();
    void resultMetricsAndReport();
    void lookupChoiceRows();
    void tornadoLayout();
    void mainWindowIntegration();
    void lookupChoiceWindowIntegration();
    void teacupWindowIntegration();
    void cancellationAndWindowDestruction();
};

void TestSensitivityDialog::ctrlClickTogglesSelection()
{
    DocumentController document;
    const EntityId first = document.createVariable(ElementKind::Variable, QPointF(0.0, 0.0));
    const EntityId second = document.createVariable(ElementKind::Stock, QPointF(180.0, 0.0));
    document.setInitialEquation(second, "1");
    DiagramScene scene(&document);
    DiagramView view(&scene);
    view.resize(800, 600);
    view.show();
    QVERIFY(QTest::qWaitForWindowExposed(&view));

    QTest::mouseClick(view.viewport(), Qt::LeftButton, Qt::NoModifier,
        view.mapFromScene(scene.item(first)->center()));
    QCOMPARE(scene.selectedElementIds(), QVector<EntityId> {first});
    QTest::mouseClick(view.viewport(), Qt::LeftButton, Qt::ControlModifier,
        view.mapFromScene(scene.item(second)->center()));
    QCOMPARE(scene.selectedElementIds().size(), 2);
    QVERIFY(scene.item(first)->isSelected());
    QVERIFY(scene.item(second)->isSelected());
    QTest::mouseClick(view.viewport(), Qt::LeftButton, Qt::ControlModifier,
        view.mapFromScene(scene.item(second)->center()));
    QCOMPARE(scene.selectedElementIds(), QVector<EntityId> {first});
    QTest::mouseClick(view.viewport(), Qt::LeftButton, Qt::ControlModifier,
        view.mapFromScene(scene.item(first)->center()));
    QVERIFY(scene.selectedElementIds().isEmpty());
}

void TestSensitivityDialog::targetSelectionAndDisabledReasons()
{
    Document document;
    const EntityId variable = document.createVariable(kDefaultViewId, ElementKind::Variable);
    const EntityId stock = document.createVariable(kDefaultViewId, ElementKind::Stock);
    const EntityId data = document.createVariable(kDefaultViewId, ElementKind::Data);
    const EntityId lookup = document.createLookup(kDefaultViewId);
    const EntityId array = document.createVariable(kDefaultViewId, ElementKind::Variable);
    document.setInitialEquation(stock, "1");
    document.defineDimension("N", 2);
    document.setDimensions(array, {"N"});
    const EntityId comment = document.createComment(kDefaultViewId, "Comment", {});
    const EntityId cloud = document.createCloud(kDefaultViewId);
    const EntityId connector = document.createConnector(kDefaultViewId, variable, stock);
    SensitivityTargetDialog dialog(document, {variable, stock, data, lookup, array, comment, cloud, connector});
    QTableWidget *table = dialog.findChild<QTableWidget *>(QStringLiteral("sensitivityTargetTable"));
    QPushButton *run = dialog.findChild<QPushButton *>(QStringLiteral("runSensitivity"));
    QVERIFY(table && run);
    QCOMPARE(table->rowCount(), 5);
    for (int row = 0; row < table->rowCount(); ++row) {
        const QTableWidgetItem *item = table->item(row, 0);
        const EntityId id = item->data(Qt::UserRole).toULongLong();
        const bool supported = id == variable || id == stock;
        QCOMPARE(bool(item->flags() & Qt::ItemIsUserCheckable), supported);
        QCOMPARE(bool(item->flags() & Qt::ItemIsEnabled), supported);
        QCOMPARE(item->checkState(), supported ? Qt::Checked : Qt::Unchecked);
        if (!supported)
            QVERIFY(!table->item(row, 1)->text().isEmpty());
    }
    QVERIFY(run->isEnabled());
    table->item(0, 0)->setCheckState(Qt::Unchecked);
    table->item(1, 0)->setCheckState(Qt::Unchecked);
    QVERIFY(!run->isEnabled());
    dialog.accept();
    QVERIFY(dialog.result() != QDialog::Accepted);
    table->item(0, 0)->setCheckState(Qt::Checked);
    QVERIFY(run->isEnabled());
    QCOMPARE(dialog.selectedTargets(), QVector<EntityId> {variable});
    dialog.reject();
    QVERIFY(dialog.result() != QDialog::Accepted);
}

void TestSensitivityDialog::resultMetricsAndReport()
{
    Document document;
    const EntityId stock = document.createVariable(kDefaultViewId, ElementKind::Stock);
    const EntityId cloud = document.createCloud(kDefaultViewId);
    const EntityId flow = document.createFlow(kDefaultViewId, cloud, stock);
    const EntityId output = document.createVariable(kDefaultViewId, ElementKind::Variable);
    const EntityId rate = document.createVariable(kDefaultViewId, ElementKind::Variable);
    const EntityId unused = document.createVariable(kDefaultViewId, ElementKind::Variable);
    document.rename(stock, "Stock");
    document.rename(output, "Output");
    document.rename(rate, "Rate");
    document.rename(unused, "Unused");
    document.setInitialEquation(stock, "10");
    document.setEquation(flow, "Rate");
    document.setEquation(output, "Stock * Rate");
    document.setEquation(rate, "2");
    document.setUnit(rate, "Month");
    document.setEquation(unused, "3");
    document.setSimulationSettings({0.0, 2.0, 1.0, 1.0});
    const SimulationCompileResult compiled = compileSimulation(document);
    QVERIFY(compiled.plan);
    const SensitivityResult value = evaluateSensitivity(*compiled.plan, *compiled.dataSnapshot, *compiled.dataOptions, *compiled.lookupValues, {QStringLiteral("output"), QStringLiteral("stock")},
        {{QStringLiteral("rate"), 2.0}, {QStringLiteral("unused"), 3.0}, {QStringLiteral("stock"), 10.0}}, {});
    QCOMPARE(value.status, SimulationRunStatus::Completed);
    QCOMPARE(value.runCount, 5);
    auto result = std::make_shared<const SensitivityResult>(value);

    SensitivityDialog dialog;
    dialog.start(document, {output, stock});
    dialog.showResult(result);
    auto *targets = dialog.findChild<QComboBox *>(QStringLiteral("sensitivityTarget"));
    auto *metrics = dialog.findChild<QComboBox *>(QStringLiteral("sensitivityMetric"));
    QVERIFY(targets && metrics);
    QCOMPARE(targets->count(), 2);
    QCOMPARE(dialog.table()->columnCount(), 3);
    QCOMPARE(dialog.table()->horizontalHeader()->sectionResizeMode(0), QHeaderView::ResizeToContents);
    QCOMPARE(dialog.table()->horizontalHeader()->sectionResizeMode(1), QHeaderView::ResizeToContents);
    QCOMPARE(dialog.table()->horizontalHeader()->sectionResizeMode(2), QHeaderView::Stretch);
    QCOMPARE(dialog.table()->rowCount(), 2);
    QCOMPARE(dialog.table()->item(0, 0)->text(), QStringLiteral("Rate = 2 (Month)"));
    QCOMPARE(dialog.table()->item(1, 0)->text(), QStringLiteral("Unused = 3"));
    const SensitivityBar &outputRate = value.targets[0].bars.front();
    QCOMPARE(outputRate.baseInput, 2.0);
    QCOMPARE(outputRate.unit, QStringLiteral("Month"));
    QCOMPARE(dialog.table()->item(0, 1)->text(), QStringLiteral("-(1.8)\n+(2.2)"));
    QCOMPARE(dialog.table()->item(0, 2)->data(Qt::UserRole).toDouble(),
        outputRate.lowerValue(SensitivityMetric::MeanAbsoluteDifference));
    QCOMPARE(dialog.table()->item(0, 2)->data(Qt::UserRole + 1).toDouble(),
        outputRate.upperValue(SensitivityMetric::MeanAbsoluteDifference));
    QVERIFY(dialog.table()->item(0, 2)->data(Qt::UserRole + 2).toBool());
    QVERIFY(dialog.reportText().contains(QStringLiteral("Target\tOutput")));
    QVERIFY(dialog.reportHtml().contains(QStringLiteral("Target: Output")));

    metrics->setCurrentIndex(static_cast<int>(SensitivityMetric::FinalValue));
    QCOMPARE(dialog.table()->item(0, 0)->text(), QStringLiteral("Rate = 2 (Month)"));
    QCOMPARE(dialog.table()->item(0, 2)->data(Qt::UserRole).toDouble(),
        outputRate.lowerValue(SensitivityMetric::FinalValue));
    QCOMPARE(dialog.table()->item(0, 2)->data(Qt::UserRole + 1).toDouble(),
        outputRate.upperValue(SensitivityMetric::FinalValue));
    QVERIFY(!dialog.table()->item(0, 2)->data(Qt::UserRole + 2).toBool());
    QCOMPARE(dialog.table()->item(0, 2)->data(Qt::UserRole + 3).toInt(),
        static_cast<int>(SensitivityMetric::FinalValue));
    QVERIFY(dialog.table()->item(0, 2)->toolTip().contains(QStringLiteral("%")));
    QVERIFY(outputRate.lowerValue(SensitivityMetric::FinalValue) < 0.0);
    QVERIFY(outputRate.upperValue(SensitivityMetric::FinalValue) > 0.0);
    QVERIFY(dialog.reportText().contains(QStringLiteral("Final value")));

    targets->setCurrentIndex(1);
    QCOMPARE(dialog.table()->rowCount(), 2);
    QVERIFY(dialog.reportText().contains(QStringLiteral("Target\tStock")));
    QVERIFY(dialog.reportHtml().contains(QStringLiteral("Target: Stock")));
    const SensitivityBar &stockRate = value.targets[1].bars.front();
    QCOMPARE(dialog.table()->item(0, 2)->data(Qt::UserRole).toDouble(),
        stockRate.lowerValue(SensitivityMetric::FinalValue));
    QCOMPARE(value.runCount, 5);

    dialog.findChild<QPushButton *>(QStringLiteral("copySensitivityReport"))->click();
    QTRY_COMPARE(QApplication::clipboard()->text(), dialog.reportText());
    const QMimeData *mime = QApplication::clipboard()->mimeData();
    QVERIFY(mime->hasHtml());
    QCOMPARE(mime->html(), dialog.reportHtml());
}

void TestSensitivityDialog::lookupChoiceRows()
{
    auto result = std::make_shared<SensitivityResult>();
    result->status = SimulationRunStatus::Completed;
    result->runCount = 5;
    SensitivityTargetResult target;
    target.targetName = QStringLiteral("Output");
    target.targetNameKey = QStringLiteral("output");
    target.status = SimulationRunStatus::Completed;
    SensitivityBar numeric;
    numeric.displayName = QStringLiteral("Rate");
    numeric.nameKey = QStringLiteral("rate");
    numeric.baseInput = 2.0;
    numeric.lowerInput = 1.8;
    numeric.upperInput = 2.2;
    numeric.lowerValues.fill(1.0, static_cast<int>(SensitivityMetric::Count));
    numeric.upperValues.fill(1.0, static_cast<int>(SensitivityMetric::Count));
    target.bars.push_back(numeric);
    SensitivityChoiceBar choices;
    choices.displayName = QStringLiteral("Scale");
    choices.nameKey = QStringLiteral("scale");
    choices.baseChoiceKey = QStringLiteral("base");
    choices.baseChoiceDisplayName = QStringLiteral("Base");
    for (const auto &entry : {qMakePair(QStringLiteral("High"), 200.0), qMakePair(QStringLiteral("Extreme"), 400.0)}) {
        SensitivityChoiceScenario scenario;
        scenario.choiceKey = entry.first.toLower();
        scenario.displayName = entry.first;
        scenario.values.fill(entry.second, static_cast<int>(SensitivityMetric::Count));
        choices.scenarios.push_back(scenario);
    }
    target.choiceBars.push_back(choices);
    result->targets.push_back(target);
    SensitivityDialog dialog;
    dialog.showResult(std::shared_ptr<const SensitivityResult>(std::move(result)));
    QCOMPARE(dialog.table()->rowCount(), 2);
    QCOMPARE(dialog.table()->item(0, 0)->text(), QStringLiteral("Scale\nBase: Base"));
    QCOMPARE(dialog.table()->item(0, 1)->text(), QStringLiteral("High\nExtreme"));
    QCOMPARE(dialog.table()->item(1, 0)->text(), QStringLiteral("Rate = 2"));
    const QVariantList values = dialog.table()->item(0, 2)->data(Qt::UserRole).toList();
    QCOMPARE(values.size(), 2);
    QCOMPARE(values[0].toDouble(), 200.0);
    QCOMPARE(values[1].toDouble(), 400.0);
    QVERIFY(dialog.table()->item(0, 2)->data(Qt::UserRole + 4).toBool());
    QVERIFY(dialog.reportText().contains(QStringLiteral("Scale\tBase\tHigh\t200")));
    QVERIFY(dialog.reportText().contains(QStringLiteral("Scale\tBase\tExtreme\t400")));
    QVERIFY(dialog.reportHtml().contains(QStringLiteral("Base choice")));
    QVERIFY(dialog.reportHtml().contains(QStringLiteral("Extreme")));
}

void TestSensitivityDialog::tornadoLayout()
{
    auto result = std::make_shared<SensitivityResult>();
    result->status = SimulationRunStatus::Completed;
    SensitivityTargetResult target;
    target.targetName = QStringLiteral("Target");
    target.targetNameKey = QStringLiteral("target");
    target.status = SimulationRunStatus::Completed;
    for (const auto &entry : {qMakePair(QStringLiteral("Positive"), QPointF(1.0, 2.0)),
             qMakePair(QStringLiteral("Negative"), QPointF(-1.0, -2.0)),
             qMakePair(QStringLiteral("Opposite"), QPointF(-1.0, 2.0))}) {
        SensitivityBar bar;
        bar.displayName = entry.first;
        bar.nameKey = entry.first.toLower();
        bar.lowerValues.fill(0.0, static_cast<int>(SensitivityMetric::Count));
        bar.upperValues.fill(0.0, static_cast<int>(SensitivityMetric::Count));
        bar.lowerValues[static_cast<int>(SensitivityMetric::VarianceDifference)] = entry.second.x();
        bar.upperValues[static_cast<int>(SensitivityMetric::VarianceDifference)] = entry.second.y();
        target.bars.push_back(bar);
    }
    result->targets.push_back(target);

    SensitivityDialog dialog;
    dialog.showResult(std::shared_ptr<const SensitivityResult>(std::move(result)));
    dialog.findChild<QComboBox *>(QStringLiteral("sensitivityMetric"))
        ->setCurrentIndex(static_cast<int>(SensitivityMetric::VarianceDifference));
    dialog.show();
    QVERIFY(QTest::qWaitForWindowExposed(&dialog));
    QApplication::processEvents();
    const QImage tableImage = dialog.table()->viewport()->grab().toImage();
    const QColor lowerColor(237, 28, 36);
    const QColor upperColor(30, 64, 220);
    for (int row = 0; row < dialog.table()->rowCount(); ++row) {
        const QRect cell = dialog.table()->visualRect(dialog.table()->model()->index(row, 2));
        const QImage image = tableImage.copy(cell);
        const QRect lower = colorBounds(image, lowerColor);
        const QRect upper = colorBounds(image, upperColor);
        QVERIFY(!lower.isEmpty());
        QVERIFY(!upper.isEmpty());
        const QString name = dialog.table()->item(row, 0)->text();
        if (name.startsWith("Positive")) {
            QVERIFY(lower.left() < image.width() / 4);
            QVERIFY(upper.left() < image.width() / 4);
        } else if (name.startsWith("Negative")) {
            QVERIFY(lower.right() > image.width() * 3 / 4);
            QVERIFY(upper.right() > image.width() * 3 / 4);
        } else {
            QVERIFY(lower.right() <= image.width() / 2);
            QVERIFY(upper.left() >= image.width() / 2);
        }
    }
}

void TestSensitivityDialog::mainWindowIntegration()
{
    MainWindow window;
    const WindowModel model = createWindowModel(window);
    auto *document = window.findChild<DocumentController *>();
    auto *simulation = window.findChild<SimulationController *>();
    auto *action = window.findChild<QAction *>(QStringLiteral("sensitivityAction"));
    QVERIFY(document && simulation && action);
    QVERIFY(!action->isEnabled());
    selectWindowTargets(window, model);
    QVERIFY(action->isEnabled());

    QTimer::singleShot(0, &window, []() {
        if (auto *dialog = qobject_cast<SensitivityTargetDialog *>(QApplication::activeModalWidget()))
            dialog->reject();
    });
    action->trigger();
    QCOMPARE(simulation->compilationCount(), quint64(0));
    QVERIFY(!simulation->isBusy());
    QVERIFY(!window.findChild<SensitivityDialog *>());

    window.show();
    QVERIFY(QTest::qWaitForWindowExposed(&window));
    QSignalSpy finished(simulation, &SimulationController::sensitivityTerminated);
    triggerAndAcceptTargets(window);
    QTRY_COMPARE(simulation->status(), SimulationSessionStatus::Completed);
    QTRY_VERIFY(!simulation->isBusy());
    QCOMPARE(finished.count(), 1);
    QCOMPARE(simulation->compilationCount(), quint64(1));
    QVERIFY(simulation->runs().isEmpty());
    auto *results = window.findChild<SensitivityDialog *>();
    QVERIFY(results);
    QCOMPARE(results->findChild<QComboBox *>(QStringLiteral("sensitivityTarget"))->count(), 2);
    QCOMPARE(results->table()->rowCount(), 1);
    results->findChild<QComboBox *>(QStringLiteral("sensitivityMetric"))->setCurrentIndex(4);
    results->findChild<QComboBox *>(QStringLiteral("sensitivityTarget"))->setCurrentIndex(1);
    QCOMPARE(simulation->compilationCount(), quint64(1));
    QCOMPARE(finished.count(), 1);
    results->close();

    triggerAndAcceptTargets(window);
    QTRY_COMPARE(finished.count(), 2);
    QTRY_VERIFY(!simulation->isBusy());
    QCOMPARE(simulation->compilationCount(), quint64(1));
    QVERIFY(simulation->runs().isEmpty());
}

void TestSensitivityDialog::lookupChoiceWindowIntegration()
{
    MainWindow window;
    const WindowModel model = createWindowModel(window);
    auto *document = window.findChild<DocumentController *>();
    auto *scene = window.findChild<DiagramScene *>();
    auto *simulation = window.findChild<SimulationController *>();
    const EntityId scale = document->createLookup(QPointF());
    document->renameElement(scale, "Scale");
    const auto base = LookupDefinition::create({0.0, 1.0}, {1.0, 1.0}, LookupKind::Continuous);
    const auto high = LookupDefinition::create({0.0, 1.0}, {3.0, 3.0}, LookupKind::Continuous);
    QVERIFY(base && high);
    const auto alternatives = LookupAlternatives::create({
        LookupAlternative(QStringLiteral("base"), QStringLiteral("Base"), *base),
        LookupAlternative(QStringLiteral("high"), QStringLiteral("High"), *high)}, QStringLiteral("base"));
    QVERIFY(alternatives && document->setLookupAlternatives(scale, *alternatives));
    QVERIFY(document->setModelParameter(scale, true));
    document->setEquation(model.output, "\"Scale\"(TIME) * Rate");
    scene->clearSelection();
    scene->item(model.output)->setSelected(true);
    window.show();
    QVERIFY(QTest::qWaitForWindowExposed(&window));
    QSignalSpy finished(simulation, &SimulationController::sensitivityTerminated);
    triggerAndAcceptTargets(window);
    QTRY_COMPARE(simulation->status(), SimulationSessionStatus::Completed);
    QTRY_VERIFY(!simulation->isBusy());
    QCOMPARE(finished.count(), 1);
    const auto result = finished.front().front().value<std::shared_ptr<const SensitivityResult>>();
    QCOMPARE(result->status, SimulationRunStatus::Completed);
    QCOMPARE(result->runCount, 4);
    QCOMPARE(result->targets.front().choiceBars.size(), 1);
    QCOMPARE(result->targets.front().choiceBars.front().scenarios.size(), 1);
    auto *results = window.findChild<SensitivityDialog *>();
    QVERIFY(results);
    QCOMPARE(results->table()->rowCount(), 2);
    QCOMPARE(results->table()->item(0, 0)->text(), QStringLiteral("Scale\nBase: Base"));
    QCOMPARE(results->table()->item(0, 1)->text(), QStringLiteral("High"));
    QCOMPARE(simulation->compilationCount(), quint64(1));
}

void TestSensitivityDialog::teacupWindowIntegration()
{
    MainWindow window;
    QVERIFY(window.openFile(QStringLiteral(QDS_TEACUP_MDL_PATH)));
    auto *document = window.findChild<DocumentController *>();
    auto *scene = window.findChild<DiagramScene *>();
    auto *simulation = window.findChild<SimulationController *>();
    const ModelElement *stock = document->document().findByName("Teacup Temperature");
    QVERIFY(stock);
    scene->clearSelection();
    scene->item(stock->id())->setSelected(true);
    QSignalSpy finished(simulation, &SimulationController::sensitivityTerminated);
    triggerAndAcceptTargets(window);
    QTRY_COMPARE(simulation->status(), SimulationSessionStatus::Completed);
    QTRY_VERIFY(!simulation->isBusy());
    QCOMPARE(finished.count(), 1);
    const auto result = finished.front().front().value<std::shared_ptr<const SensitivityResult>>();
    QCOMPARE(result->status, SimulationRunStatus::Completed);
    QCOMPARE(result->runCount, 5);
    QCOMPARE(result->targets.size(), 1);
    QCOMPARE(result->targets.front().bars.size(), 2);
    const SensitivityBar &room = result->targets.front().bars[0];
    const SensitivityBar &characteristic = result->targets.front().bars[1];
    QCOMPARE(room.displayName, QStringLiteral("Room Temperature"));
    QCOMPARE(characteristic.displayName, QStringLiteral("Characteristic Time"));
    QVERIFY(std::abs(room.lowerValue(SensitivityMetric::MeanAbsoluteDifference) - 4.78845) < 1.0e-4);
    QVERIFY(std::abs(room.upperValue(SensitivityMetric::MeanAbsoluteDifference) - 4.78845) < 1.0e-4);
    QVERIFY(std::abs(characteristic.lowerValue(SensitivityMetric::MeanAbsoluteDifference) - 3.01923) < 1.0e-4);
    QVERIFY(std::abs(characteristic.upperValue(SensitivityMetric::MeanAbsoluteDifference) - 2.85639) < 1.0e-4);
    auto *results = window.findChild<SensitivityDialog *>();
    QVERIFY(results);
    QCOMPARE(results->table()->rowCount(), 2);
    QCOMPARE(results->table()->item(0, 0)->text(), QStringLiteral("Room Temperature = 70 (Degrees Fahrenheit)"));
    QCOMPARE(results->table()->item(1, 0)->text(), QStringLiteral("Characteristic Time = 10 (Minutes)"));
    QCOMPARE(results->table()->item(0, 1)->text(), QStringLiteral("-(63)\n+(77)"));
    QCOMPARE(results->table()->item(1, 1)->text(), QStringLiteral("-(9)\n+(11)"));
    QCOMPARE(results->table()->item(0, 2)->data(Qt::UserRole).toDouble(),
        room.lowerValue(SensitivityMetric::MeanAbsoluteDifference));
    QCOMPARE(results->table()->item(0, 2)->data(Qt::UserRole + 1).toDouble(),
        room.upperValue(SensitivityMetric::MeanAbsoluteDifference));
    QCOMPARE(results->table()->item(1, 2)->data(Qt::UserRole).toDouble(),
        characteristic.lowerValue(SensitivityMetric::MeanAbsoluteDifference));
    QCOMPARE(results->table()->item(1, 2)->data(Qt::UserRole + 1).toDouble(),
        characteristic.upperValue(SensitivityMetric::MeanAbsoluteDifference));
}

void TestSensitivityDialog::cancellationAndWindowDestruction()
{
    MainWindow window;
    const WindowModel model = createWindowModel(window, 10000000.0);
    selectWindowTargets(window, model);
    auto *simulation = window.findChild<SimulationController *>();
    triggerAndAcceptTargets(window);
    auto *results = window.findChild<SensitivityDialog *>();
    QVERIFY(results);
    results->findChild<QPushButton *>(QStringLiteral("cancelSensitivity"))->click();
    QTRY_COMPARE(simulation->status(), SimulationSessionStatus::Cancelled);
    QTRY_VERIFY(!simulation->isBusy());
    QVERIFY(results->findChild<QLabel *>(QStringLiteral("sensitivityStatus"))->text().contains("cancelled"));
    QCOMPARE(results->findChild<QComboBox *>(QStringLiteral("sensitivityTarget"))->count(), 0);
    QVERIFY(simulation->runs().isEmpty());

    auto *closing = new MainWindow;
    const WindowModel closingModel = createWindowModel(*closing, 10000000.0);
    selectWindowTargets(*closing, closingModel);
    triggerAndAcceptTargets(*closing);
    QVERIFY(closing->findChild<SimulationController *>()->isBusy());
    delete closing;
    QCoreApplication::processEvents();
}

} // namespace

QObject *createTestSensitivityDialog()
{
    return new TestSensitivityDialog;
}
#include "TestSensitivityDialog.moc"
