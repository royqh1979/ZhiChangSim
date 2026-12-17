#include "DocumentController.h"
#include "CanvasChartWidget.h"
#include "ChartItem.h"
#include "DiagramItems.h"
#include "DiagramPalette.h"
#include "DiagramScene.h"
#include "MainWindow.h"
#include "ModelParameterChoice.h"
#include "RunsCompareModel.h"
#include "SeriesTable.h"
#include "SimulationController.h"
#include "TimeSeriesChartWidget.h"

#include <QAction>
#include <QApplication>
#include <QChart>
#include <QCheckBox>
#include <QComboBox>
#include <QDialog>
#include <QFile>
#include <QFileInfo>
#include <QGraphicsProxyWidget>
#include <QImage>
#include <QLabel>
#include <QLayout>
#include <QLineSeries>
#include <QListWidget>
#include <QPainter>
#include <QSignalSpy>
#include <QSlider>
#include <QStyleOptionGraphicsItem>
#include <QTemporaryDir>
#include <QTableView>
#include <QToolBar>
#include <QValueAxis>
#include <QtTest>

#include <algorithm>

using namespace qds::core;

namespace {

struct ModelIds {
    EntityId rate = 0;
    EntityId output = 0;
};

ModelIds createModel(DocumentController &document, const QString &outputEquation = QStringLiteral("rate"))
{
    ModelIds ids;
    ids.rate = document.createVariable(ElementKind::Variable, QPointF());
    document.renameElement(ids.rate, QStringLiteral("rate"));
    document.setEquation(ids.rate, QStringLiteral("2"));
    if (!document.setModelParameter(ids.rate, true))
        return {};
    ids.output = document.createVariable(ElementKind::Variable, QPointF(200.0, 0.0));
    document.renameElement(ids.output, QStringLiteral("output"));
    document.setEquation(ids.output, outputEquation);
    document.setSimulationSettings({0.0, 2.0, 1.0, 1.0});
    return ids;
}

EntityId createLookupParameter(DocumentController &document, const QString &name, const QPointF &position)
{
    const EntityId id = document.createLookup(position);
    document.renameElement(id, name);
    const auto base = LookupDefinition::create({0.0, 1.0}, {2.0, 2.0}, LookupKind::Continuous);
    const auto high = LookupDefinition::create({0.0, 1.0}, {3.0, 3.0}, LookupKind::Continuous);
    if (!base || !high)
        return 0;
    const auto alternatives = LookupAlternatives::create({
        LookupAlternative(QStringLiteral("base"), QStringLiteral("Base"), *base),
        LookupAlternative(QStringLiteral("high"), QStringLiteral("High"), *high)}, QStringLiteral("base"));
    if (!alternatives || !document.setLookupAlternatives(id, *alternatives)
        || !document.setModelParameter(id, true))
        return 0;
    return id;
}

void waitLive(SimulationController &controller)
{
    QTRY_VERIFY(!controller.isBusy());
    QTRY_VERIFY(controller.liveRun() != nullptr);
    QCOMPARE(controller.liveRun()->status(), SimulationRunStatus::Completed);
}

QList<CanvasChartWidget *> canvasCharts(DiagramScene *scene)
{
    QList<ChartItem *> items;
    for (QGraphicsItem *graphics : scene->items()) {
        if (auto *chart = qobject_cast<ChartItem *>(graphics->toGraphicsObject()))
            items.push_back(chart);
    }
    std::sort(items.begin(), items.end(), [](const ChartItem *left, const ChartItem *right) {
        return left->id() < right->id();
    });
    QList<CanvasChartWidget *> result;
    for (ChartItem *item : items)
        result.push_back(item->widget());
    return result;
}

QCheckBox *liveLegendItem(CanvasChartWidget *chart)
{
    const auto items = chart->findChildren<QCheckBox *>(QStringLiteral("chartLiveLegendItem"));
    return items.isEmpty() ? nullptr : items.back();
}

QtCharts::QLineSeries *liveSeries(CanvasChartWidget *chart)
{
    for (QtCharts::QAbstractSeries *series : chart->chart()->chart()->series()) {
        if (series->property("runId").toULongLong() == 0)
            return qobject_cast<QtCharts::QLineSeries *>(series);
    }
    return nullptr;
}

int colorPixelCount(const VariableItem &item, const QColor &color)
{
    const QRectF bounds = item.boundingRect();
    QImage image(qMax(1, qCeil(bounds.width() * 3.0)), qMax(1, qCeil(bounds.height() * 3.0)),
        QImage::Format_ARGB32);
    image.fill(Qt::white);
    QPainter painter(&image);
    painter.scale(3.0, 3.0);
    painter.translate(-bounds.topLeft());
    QStyleOptionGraphicsItem option;
    const_cast<VariableItem &>(item).paint(&painter, &option, nullptr);
    painter.end();
    int count = 0;
    for (int y = 0; y < image.height(); ++y) {
        for (int x = 0; x < image.width(); ++x)
            count += image.pixelColor(x, y) == color ? 1 : 0;
    }
    return count;
}

void discardDeferredDeletes()
{
    QCoreApplication::sendPostedEvents(nullptr, QEvent::DeferredDelete);
}

QComboBox *parameterChoice(DiagramScene *scene)
{
    for (QGraphicsItem *item : scene->items()) {
        auto *proxy = qgraphicsitem_cast<QGraphicsProxyWidget *>(item);
        if (proxy && qobject_cast<ModelParameterChoice *>(proxy->widget()))
            return proxy->widget()->findChild<QComboBox *>(QStringLiteral("modelParameterChoice"));
    }
    return nullptr;
}

QSlider *parameterSlider(DiagramScene *scene)
{
    for (QGraphicsItem *item : scene->items()) {
        auto *proxy = qgraphicsitem_cast<QGraphicsProxyWidget *>(item);
        if (!proxy || !proxy->widget())
            continue;
        if (QSlider *slider = proxy->widget()->findChild<QSlider *>(QStringLiteral("modelParameterSlider")))
            return slider;
    }
    return nullptr;
}

class TestLiveSimulation : public QObject
{
    Q_OBJECT

private slots:
    void liveSessionAndSnapshot();
    void latestValueWinsWithoutRecompilation();
    void definitionChangesControlLiveRefresh();
    void lookupAndDataChangesRefreshLive();
    void lookupChoiceLatestWinsAndRunData();
    void applyRunParametersRefreshLive();
    void sessionSeedReproducesRandomRuns();
    void explicitRunAndResetIsolation();
    void compilationFailureAndRecovery();
    void cancelAndContinueLiveSession();
    void cancelActionStopsLiveSession();
    void resetAndDestructionDuringLiveRun();
    void mainWindowActionsAndTable();
    void canvasLiveVisibilityAndViewport();
    void modelParameterAppearanceAndSlider();
};

void TestLiveSimulation::liveSessionAndSnapshot()
{
    DocumentController document;
    const ModelIds ids = createModel(document);
    SimulationController controller(&document);
    QTemporaryDir directory;
    QVERIFY(directory.isValid());
    controller.configureDocument(directory.filePath(QStringLiteral("model.qds")), false, {});
    QSignalSpy ready(&controller, &SimulationController::liveRunReady);
    QVERIFY(controller.setLiveSimulationEnabled(true));
    waitLive(controller);
    QVERIFY(controller.liveSimulationEnabled());
    QVERIFY(controller.liveSessionSeed() != 0);
    QCOMPARE(controller.liveRun()->name(), QStringLiteral("Live"));
    QCOMPARE(controller.liveRun()->id(), RunId(0));
    QCOMPARE(controller.liveRun()->series(QStringLiteral("output")), (QVector<double> {2.0, 2.0, 2.0}));
    QVERIFY(controller.runs().isEmpty());
    QVERIFY(!controller.lastRun());
    QCOMPARE(controller.compilationCount(), quint64(1));

    document.setModelParameterValue(ids.rate, 3.0);
    QTRY_VERIFY(controller.liveRun()->literalValue(QStringLiteral("rate")).value_or(0.0) == 3.0);
    QTRY_VERIFY(!controller.isBusy());
    QCOMPARE(controller.compilationCount(), quint64(1));
    QCOMPARE(controller.liveRun()->series(QStringLiteral("output")), (QVector<double> {3.0, 3.0, 3.0}));
    const int undoCount = document.undoStack().count();
    const RunId snapshot = controller.takeSnapshot();
    QVERIFY(snapshot != 0);
    QCOMPARE(controller.runEntries().front().displayName, QStringLiteral("Snapshot1"));
    QCOMPARE(controller.runEntries().front().run->literalValue(QStringLiteral("rate")).value_or(0.0), 3.0);
    QCOMPARE(document.undoStack().count(), undoCount);
    QVERIFY(!controller.lastRun());
    QVERIFY(ready.count() >= 2);
    const QString snapshotPath = controller.runEntries().front().filePath;
    QVERIFY(!snapshotPath.isEmpty());
    QVERIFY(QFileInfo::exists(snapshotPath));
    QVERIFY(controller.setRunLoaded(snapshot, false));
    QVERIFY(!controller.runEntries().front().run);
    QVERIFY(controller.liveRun());
    QVERIFY(controller.setRunLoaded(snapshot, true));
    QCOMPARE(controller.runEntries().front().run->literalValue(QStringLiteral("rate")).value_or(0.0), 3.0);

    const quint32 oldSeed = controller.liveSessionSeed();
    QVERIFY(controller.setLiveSimulationEnabled(false));
    QVERIFY(!controller.liveRun());
    QCOMPARE(controller.runEntries().size(), 1);
    QCOMPARE(controller.liveSessionSeed(), quint32(0));
    QVERIFY(oldSeed != 0);
}

void TestLiveSimulation::latestValueWinsWithoutRecompilation()
{
    DocumentController document;
    const ModelIds ids = createModel(document);
    document.setSimulationSettings({0.0, 2000.0, 1.0, 1.0});
    SimulationController controller(&document);
    QVERIFY(controller.setLiveSimulationEnabled(true));
    waitLive(controller);
    QSignalSpy ready(&controller, &SimulationController::liveRunReady);
    for (int index = 0; index < 30; ++index)
        document.setModelParameterValue(ids.rate, index + 3.0);
    QTRY_VERIFY(!controller.isBusy());
    QTRY_VERIFY(controller.liveRun()->literalValue(QStringLiteral("rate")).value_or(0.0) == 32.0);
    QCOMPARE(controller.liveRun()->series(QStringLiteral("output")).last(), 32.0);
    QCOMPARE(controller.compilationCount(), quint64(1));
    QVERIFY(ready.count() < 30);
}

void TestLiveSimulation::definitionChangesControlLiveRefresh()
{
    DocumentController document;
    const ModelIds ids = createModel(document);
    const EntityId fixed = document.createVariable(ElementKind::Variable, QPointF(0.0, 200.0));
    document.renameElement(fixed, QStringLiteral("fixed"));
    document.setEquation(fixed, QStringLiteral("2"));
    document.setEquation(ids.output, QStringLiteral("rate * fixed"));
    SimulationController controller(&document);
    QVERIFY(controller.setLiveSimulationEnabled(true));
    waitLive(controller);
    QCOMPARE(controller.compilationCount(), quint64(1));
    QSignalSpy ready(&controller, &SimulationController::liveRunReady);

    QVERIFY(document.setModelParameter(ids.rate, false));
    QCoreApplication::processEvents();
    QCOMPARE(ready.count(), 0);
    QVERIFY(document.setModelParameter(ids.rate, true));
    QCoreApplication::processEvents();
    QCOMPARE(ready.count(), 0);
    QVERIFY(document.setParameterRange(ids.rate, SimulationRange {0.0, 20.0, 0.5}));
    QCoreApplication::processEvents();
    QCOMPARE(ready.count(), 0);

    document.setEquation(fixed, QStringLiteral("3"));
    QTRY_VERIFY(!controller.isBusy());
    QTRY_VERIFY(controller.liveRun() && controller.liveRun()->series(QStringLiteral("output")).last() == 6.0);
    QCOMPARE(controller.compilationCount(), quint64(1));

    QVERIFY(document.setModelParameterValue(ids.rate, 4.0));
    QTRY_VERIFY(!controller.isBusy());
    QTRY_VERIFY(controller.liveRun() && controller.liveRun()->series(QStringLiteral("output")).last() == 12.0);
    QCOMPARE(controller.compilationCount(), quint64(1));

    const int beforeEquivalent = ready.count();
    document.setEquation(fixed, QStringLiteral("3.0"));
    QCoreApplication::processEvents();
    QCOMPARE(ready.count(), beforeEquivalent);

    document.setEquation(ids.output, QStringLiteral("rate * fixed + 0"));
    QTRY_VERIFY(!controller.isBusy());
    QCOMPARE(controller.compilationCount(), quint64(2));
    QTRY_VERIFY(controller.liveRun() && controller.liveRun()->series(QStringLiteral("output")).last() == 12.0);

    document.undoStack().undo();
    QTRY_VERIFY(!controller.isBusy());
    QCOMPARE(controller.compilationCount(), quint64(3));
    document.undoStack().redo();
    QTRY_VERIFY(!controller.isBusy());
    QCOMPARE(controller.compilationCount(), quint64(4));
}

void TestLiveSimulation::lookupAndDataChangesRefreshLive()
{
    DocumentController document;
    const EntityId table = document.createLookup(QPointF());
    document.renameElement(table, QStringLiteral("Rate Table"));
    const auto initialLookup = LookupDefinition::create({0.0, 1.0}, {0.0, 2.0}, LookupKind::Continuous);
    const auto changedLookup = LookupDefinition::create({0.0, 1.0}, {0.0, 4.0}, LookupKind::Continuous);
    QVERIFY(initialLookup && changedLookup);
    QVERIFY(document.setLookup(table, initialLookup));
    const EntityId input = document.createVariable(ElementKind::Data, QPointF(0.0, 150.0));
    document.renameElement(input, QStringLiteral("input"));
    const auto initialData = DataSeries::create({0.0, 1.0}, {10.0, 20.0});
    const auto changedData = DataSeries::create({0.0, 1.0}, {20.0, 40.0});
    QVERIFY(initialData && changedData);
    QVERIFY(document.setDataDefinition(input, QString(), DataInterpolationMode::Interpolate, *initialData));
    const EntityId output = document.createVariable(ElementKind::Variable, QPointF(250.0, 0.0));
    document.renameElement(output, QStringLiteral("output"));
    document.setEquation(output, QStringLiteral("\"Rate Table\"(TIME) + input"));
    QVERIFY(document.setSimulationSettings({0.0, 1.0, 0.5, 0.5}));

    SimulationController controller(&document);
    QVERIFY(controller.setLiveSimulationEnabled(true));
    waitLive(controller);
    QCOMPARE(controller.compilationCount(), quint64(1));
    QCOMPARE(controller.liveRun()->series(QStringLiteral("output")), (QVector<double> {10.0, 16.0, 22.0}));
    QSignalSpy ready(&controller, &SimulationController::liveRunReady);

    QVERIFY(document.setLookup(table, initialLookup));
    QVERIFY(document.setDataDefinition(input, QString(), DataInterpolationMode::Interpolate, *initialData));
    QCoreApplication::processEvents();
    QCOMPARE(ready.count(), 0);
    QCOMPARE(controller.compilationCount(), quint64(1));

    QVERIFY(document.setLookup(table, changedLookup));
    QTRY_VERIFY(!controller.isBusy());
    QTRY_VERIFY(controller.liveRun()
        && controller.liveRun()->series(QStringLiteral("output")) == (QVector<double> {10.0, 17.0, 24.0}));
    QCOMPARE(controller.compilationCount(), quint64(1));

    QVERIFY(document.setDataDefinition(input, QString(), DataInterpolationMode::Interpolate, *changedData));
    QTRY_VERIFY(!controller.isBusy());
    QTRY_VERIFY(controller.liveRun()
        && controller.liveRun()->series(QStringLiteral("output")) == (QVector<double> {20.0, 32.0, 44.0}));
    QCOMPARE(controller.compilationCount(), quint64(1));
    QCOMPARE(controller.dataPreparationCount(), quint64(3));

    QVERIFY(document.setDataDefinition(input, QString(), DataInterpolationMode::HoldBackward, *changedData));
    QTRY_VERIFY(!controller.isBusy());
    QTRY_VERIFY(controller.liveRun()
        && controller.liveRun()->series(QStringLiteral("output")) == (QVector<double> {20.0, 22.0, 44.0}));
    QCOMPARE(controller.compilationCount(), quint64(1));
    QCOMPARE(controller.dataPreparationCount(), quint64(4));
    QVERIFY(controller.setLiveSimulationEnabled(false));
}

void TestLiveSimulation::lookupChoiceLatestWinsAndRunData()
{
    QTemporaryDir directory;
    QVERIFY(directory.isValid());
    QFile file(directory.filePath(QStringLiteral("input.csv")));
    const QByteArray content("Time,0,1\nData,3,5\n");
    QVERIFY(file.open(QIODevice::WriteOnly));
    QCOMPARE(file.write(content), content.size());
    file.close();

    MainWindow window;
    window.show();
    QVERIFY(QTest::qWaitForWindowExposed(&window));
    auto *document = window.findChild<DocumentController *>();
    auto *simulation = window.findChild<SimulationController *>();
    auto *scene = window.findChild<DiagramScene *>();
    simulation->configureDocument(directory.filePath(QStringLiteral("model.qds")), false, {});
    const EntityId table = createLookupParameter(*document, QStringLiteral("scale"), QPointF());
    const EntityId input = document->createVariable(ElementKind::Data, QPointF(0.0, 150.0));
    document->renameElement(input, QStringLiteral("input"));
    document->setEquation(input, QStringLiteral("GET_DIRECT_DATA('input.csv', '', '1', 'B2')"));
    const EntityId scaled = document->createVariable(ElementKind::Data, QPointF(200.0, 150.0));
    document->renameElement(scaled, QStringLiteral("scaled"));
    document->setEquation(scaled, QStringLiteral("input * scale(0)"));
    const EntityId output = document->createVariable(ElementKind::Variable, QPointF(250.0, 0.0));
    document->renameElement(output, QStringLiteral("output"));
    document->setEquation(output,
        QStringLiteral("scale(TIME) + GET_DATA_AT_TIME(scaled, TIME) + RANDOM UNIFORM(0, 1, 0)"));
    document->setSimulationSettings({0.0, 1.0, 1.0, 1.0});

    QAction *liveAction = window.findChild<QAction *>(QStringLiteral("liveSimulationAction"));
    liveAction->trigger();
    waitLive(*simulation);
    QCOMPARE(simulation->liveRun()->series(QStringLiteral("scaled")), (QVector<double> {6.0, 10.0}));
    const QVector<double> initialBase = simulation->liveRun()->series(QStringLiteral("output"));
    QCOMPARE(simulation->compilationCount(), quint64(1));
    QCOMPARE(simulation->dataPreparationCount(), quint64(1));
    QCOMPARE(simulation->externalDataAnalysisCount(), quint64(1));
    QCOMPARE(simulation->externalFileReadCount(), quint64(1));
    scene->clearSelection();
    scene->item(table)->setSelected(true);
    QComboBox *choice = parameterChoice(scene);
    QVERIFY(choice && choice->isVisible());
    const int high = choice->findData(QStringLiteral("high"));
    const int base = choice->findData(QStringLiteral("base"));
    QVERIFY(high >= 0 && base >= 0);

    choice->setCurrentIndex(high);
    emit choice->activated(high);
    QTRY_VERIFY(simulation->liveRun()->series(QStringLiteral("scaled")) == (QVector<double> {9.0, 15.0}));
    QTRY_VERIFY(!simulation->isBusy());
    choice->setCurrentIndex(base);
    emit choice->activated(base);
    QTRY_VERIFY(simulation->liveRun()->series(QStringLiteral("scaled")) == (QVector<double> {6.0, 10.0}));
    QTRY_VERIFY(!simulation->isBusy());
    QCOMPARE(simulation->liveRun()->series(QStringLiteral("output")), initialBase);
    QCOMPARE(simulation->compilationCount(), quint64(1));
    QCOMPARE(simulation->dataPreparationCount(), quint64(3));
    QCOMPARE(simulation->externalDataAnalysisCount(), quint64(1));
    QCOMPARE(simulation->externalFileReadCount(), quint64(1));

    QSignalSpy ready(simulation, &SimulationController::liveRunReady);
    for (int index = 0; index < 30; ++index) {
        const int selected = index % 2 == 0 ? base : high;
        choice->setCurrentIndex(selected);
        emit choice->activated(selected);
    }
    QTRY_VERIFY(simulation->liveRun()->series(QStringLiteral("scaled")) == (QVector<double> {9.0, 15.0}));
    QTRY_VERIFY(!simulation->isBusy());
    QCOMPARE(choice->currentData().toString(), QStringLiteral("high"));
    QVERIFY(ready.count() < 30);
    QCOMPARE(simulation->compilationCount(), quint64(1));
    QCOMPARE(simulation->dataPreparationCount(), quint64(32));
    QCOMPARE(simulation->externalDataAnalysisCount(), quint64(1));
    QCOMPARE(simulation->externalFileReadCount(), quint64(1));

    const QVector<double> highResult = simulation->liveRun()->series(QStringLiteral("output"));
    const auto liveChoice = simulation->liveRun()->lookupChoice(QStringLiteral("scale"));
    QVERIFY(liveChoice && liveChoice->choiceKey == QStringLiteral("high"));
    const RunId snapshot = simulation->takeSnapshot();
    QVERIFY(snapshot != 0);
    QCOMPARE(simulation->runEntries().front().run->series(QStringLiteral("output")), highResult);
    const auto snapshotChoice = simulation->runEntries().front().run->lookupChoice(QStringLiteral("scale"));
    QVERIFY(snapshotChoice && snapshotChoice->choiceKey == QStringLiteral("high"));
    choice->setCurrentIndex(base);
    emit choice->activated(base);
    QTRY_VERIFY(simulation->liveRun()->series(QStringLiteral("scaled")) == (QVector<double> {6.0, 10.0}));
    QTRY_VERIFY(!simulation->isBusy());
    QCOMPARE(simulation->runEntries().front().run->series(QStringLiteral("output")), highResult);
    QCOMPARE(simulation->runEntries().front().run->lookupChoice(QStringLiteral("scale"))->choiceKey,
        QStringLiteral("high"));
    QVERIFY(simulation->setRunLoaded(snapshot, false));
    QVERIFY(simulation->setRunLoaded(snapshot, true));
    QCOMPARE(simulation->runEntries().front().run->lookupChoice(QStringLiteral("scale"))->choiceKey,
        QStringLiteral("high"));
    QCOMPARE(simulation->externalFileReadCount(), quint64(1));
    liveAction->trigger();
}

void TestLiveSimulation::applyRunParametersRefreshLive()
{
    DocumentController document;
    const ModelIds ids = createModel(document);
    SimulationController controller(&document);
    QVERIFY(controller.start(QStringLiteral("Baseline")));
    QTRY_VERIFY(!controller.isBusy());
    QCOMPARE(controller.status(), SimulationSessionStatus::Completed);
    const RunId baseline = controller.lastRunId();
    QVERIFY(controller.setLiveSimulationEnabled(true));
    waitLive(controller);
    QCOMPARE(controller.liveRun()->series(QStringLiteral("output")).last(), 2.0);

    QVERIFY(document.setModelParameterValue(ids.rate, 4.0));
    QTRY_VERIFY(!controller.isBusy());
    QTRY_VERIFY(controller.liveRun()->series(QStringLiteral("output")).last() == 4.0);
    const auto applied = controller.applyModelParametersFromRun(baseline);
    QVERIFY(applied && *applied == 1);
    QTRY_VERIFY(!controller.isBusy());
    QTRY_VERIFY(controller.liveRun()->series(QStringLiteral("output")).last() == 2.0);
    QCOMPARE(controller.compilationCount(), quint64(1));
    QCOMPARE(controller.runEntries().front().revisionStatus, RunRevisionStatus::Current);
    QVERIFY(controller.setLiveSimulationEnabled(false));
}

void TestLiveSimulation::sessionSeedReproducesRandomRuns()
{
    DocumentController document;
    const ModelIds ids = createModel(document, QStringLiteral("RANDOM UNIFORM(0, 10, 0) * rate"));
    SimulationController controller(&document);
    QVERIFY(controller.setLiveSimulationEnabled(true));
    waitLive(controller);
    const QVector<double> first = controller.liveRun()->series(QStringLiteral("output"));
    const quint32 firstSeed = controller.liveSessionSeed();
    QVERIFY(controller.requestLiveRun());
    waitLive(controller);
    QCOMPARE(controller.liveRun()->series(QStringLiteral("output")), first);
    QCOMPARE(controller.liveSessionSeed(), firstSeed);
    QVERIFY(controller.setLiveSimulationEnabled(false));
    QVERIFY(controller.setLiveSimulationEnabled(true));
    waitLive(controller);
    QVERIFY(controller.liveSessionSeed() != firstSeed);
    QVERIFY(controller.liveRun()->series(QStringLiteral("output")) != first);
    document.setModelParameterValue(ids.rate, 4.0);
}

void TestLiveSimulation::explicitRunAndResetIsolation()
{
    DocumentController document;
    const ModelIds ids = createModel(document);
    SimulationController controller(&document);
    QVERIFY(controller.setLiveSimulationEnabled(true));
    waitLive(controller);
    QVERIFY(controller.start(QStringLiteral("Named")));
    QTRY_VERIFY(!controller.isBusy());
    QCOMPARE(controller.status(), SimulationSessionStatus::Completed);
    QCOMPARE(controller.runEntries().size(), 1);
    QCOMPARE(controller.runEntries().front().displayName, QStringLiteral("Named"));
    QVERIFY(controller.lastRun());
    QCOMPARE(controller.lastRunName(), QStringLiteral("Named"));
    QVERIFY(controller.liveRun());
    controller.reset();
    QVERIFY(!controller.liveSimulationEnabled());
    QVERIFY(!controller.liveRun());
    QVERIFY(controller.runs().isEmpty());
    document.setModelParameterValue(ids.rate, 5.0);
}

void TestLiveSimulation::compilationFailureAndRecovery()
{
    DocumentController document;
    const ModelIds ids = createModel(document, QStringLiteral("missing +"));
    SimulationController controller(&document);
    QSignalSpy failures(&controller, &SimulationController::compilationFailed);
    QVERIFY(!controller.setLiveSimulationEnabled(true));
    QVERIFY(controller.liveSimulationEnabled());
    QCOMPARE(failures.count(), 1);
    QVERIFY(!controller.liveRun());
    QVERIFY(!controller.liveRun() || controller.liveRun()->status() != SimulationRunStatus::Completed);
    document.setEquation(ids.output, QStringLiteral("rate"));
    waitLive(controller);
    QCOMPARE(controller.liveRun()->series(QStringLiteral("output")), (QVector<double> {2.0, 2.0, 2.0}));
    QVERIFY(controller.setLiveSimulationEnabled(false));
}

void TestLiveSimulation::cancelAndContinueLiveSession()
{
    DocumentController document;
    const ModelIds ids = createModel(document);
    document.setSimulationSettings({0.0, 1000000.0, 1.0, 1.0});
    SimulationController controller(&document);
    QVERIFY(controller.setLiveSimulationEnabled(true));
    controller.cancel();
    QTRY_VERIFY(!controller.isBusy());
    QCOMPARE(controller.status(), SimulationSessionStatus::Cancelled);
    QVERIFY(controller.liveSimulationEnabled());
    QVERIFY(!controller.liveRun());
    QVERIFY(document.setSimulationSettings({0.0, 2.0, 1.0, 1.0}));
    document.setModelParameterValue(ids.rate, 3.0);
    waitLive(controller);
    QCOMPARE(controller.liveRun()->series(QStringLiteral("output")).last(), 3.0);
    QCOMPARE(controller.compilationCount(), quint64(2));
    QVERIFY(controller.setLiveSimulationEnabled(false));
}

void TestLiveSimulation::cancelActionStopsLiveSession()
{
    MainWindow window;
    window.show();
    QVERIFY(QTest::qWaitForWindowExposed(&window));
    auto *document = window.findChild<DocumentController *>();
    auto *simulation = window.findChild<SimulationController *>();
    createModel(*document);
    auto *liveAction = window.findChild<QAction *>(QStringLiteral("liveSimulationAction"));
    auto *cancelAction = window.findChild<QAction *>(QStringLiteral("cancelAction"));
    auto *lockAction = window.findChild<QAction *>(QStringLiteral("lockAction"));
    auto *toolBar = window.findChild<QToolBar *>(QStringLiteral("simulationToolBar"));
    QVERIFY(liveAction && cancelAction && lockAction && toolBar);
    QVERIFY(toolBar->actions().indexOf(liveAction) < toolBar->actions().indexOf(cancelAction));
    liveAction->trigger();
    waitLive(*simulation);
    QVERIFY(cancelAction->isEnabled());
    QVERIFY(!lockAction->isEnabled());
    cancelAction->trigger();
    QTRY_VERIFY(!simulation->liveSimulationEnabled());
    QTRY_VERIFY(!simulation->liveRun());
    QVERIFY(!liveAction->isChecked());
    QVERIFY(!cancelAction->isEnabled());
    QVERIFY(lockAction->isEnabled());
}

void TestLiveSimulation::resetAndDestructionDuringLiveRun()
{
    for (int iteration = 0; iteration < 3; ++iteration) {
        DocumentController document;
        createModel(document);
        document.setSimulationSettings({0.0, 10000.0, 1.0, 1.0});
        auto *controller = new SimulationController(&document);
        controller->setLiveSimulationEnabled(true);
        controller->reset();
        QCoreApplication::processEvents();
        QVERIFY(!controller->liveSimulationEnabled());
        QVERIFY(!controller->liveRun());
        delete controller;
    }
    DocumentController document;
    createModel(document);
    document.setSimulationSettings({0.0, 10000.0, 1.0, 1.0});
    auto *controller = new SimulationController(&document);
    controller->setLiveSimulationEnabled(true);
    delete controller;
    QCoreApplication::processEvents();
    discardDeferredDeletes();
}

void TestLiveSimulation::mainWindowActionsAndTable()
{
    MainWindow window;
    window.show();
    QVERIFY(QTest::qWaitForWindowExposed(&window));
    auto *document = window.findChild<DocumentController *>();
    auto *simulation = window.findChild<SimulationController *>();
    const ModelIds ids = createModel(*document);
    simulation->setWorkbenchVariable(ids.output);
    auto *liveAction = window.findChild<QAction *>(QStringLiteral("liveSimulationAction"));
    auto *snapshotAction = window.findChild<QAction *>(QStringLiteral("snapshotAction"));
    QVERIFY(liveAction && liveAction->isCheckable());
    QVERIFY(snapshotAction && !snapshotAction->isEnabled());
    liveAction->trigger();
    waitLive(*simulation);
    QTRY_VERIFY(snapshotAction->isEnabled());
    QVERIFY(simulation->runEntries().isEmpty());

    auto *resultsDialog = window.findChild<QDialog *>(QStringLiteral("runResultsDialog"));
    auto *resultsChart = resultsDialog->findChild<TimeSeriesChartWidget *>(QStringLiteral("resultsChart"));
    QVERIFY(resultsDialog && resultsDialog->isVisible());
    QVERIFY(resultsChart);
    QTRY_COMPARE(resultsChart->chart()->series().size(), 1);
    window.findChild<QAction *>(QStringLiteral("graphAction"))->trigger();
    QVERIFY(resultsDialog->isVisible());
    QCOMPARE(resultsChart->chart()->series().front()->property("runId").toULongLong(), qulonglong(0));
    auto *resultLine = qobject_cast<QtCharts::QLineSeries *>(resultsChart->chart()->series().front());
    QVERIFY(resultLine);
    QCOMPARE(resultLine->points().last().y(), 2.0);
    auto *runStatus = resultsDialog->findChild<QLabel *>(QStringLiteral("runStatusLabel"));
    QVERIFY(runStatus && runStatus->text().contains(QStringLiteral("Live")));
    auto *datasets = resultsDialog->findChild<QListWidget *>(QStringLiteral("datasetsList"));
    QVERIFY(datasets);
    QCOMPARE(datasets->count(), 1);
    QCOMPARE(datasets->item(0)->text(), QStringLiteral("Live"));
    QCOMPARE(datasets->item(0)->checkState(), Qt::Checked);
    QVERIFY(!(datasets->item(0)->flags() & Qt::ItemIsUserCheckable));

    window.findChild<QAction *>(QStringLiteral("tableAction"))->trigger();
    auto *table = window.findChild<SeriesTable *>(QStringLiteral("resultsTable"));
    QVERIFY(table);
    QTRY_VERIFY(table->horizontalHeaderItem(1) != nullptr);
    QCOMPARE(table->horizontalHeaderItem(1)->text(), QStringLiteral("Live"));
    QCOMPARE(table->item(0, 1)->text(), QStringLiteral("2"));
    snapshotAction->trigger();
    QCOMPARE(simulation->runEntries().size(), 1);
    QCOMPARE(simulation->runEntries().front().displayName, QStringLiteral("Snapshot1"));
    const RunId snapshot = simulation->runEntries().front().id;
    QCOMPARE(table->horizontalHeaderItem(1)->text(), QStringLiteral("Live"));
    QVERIFY(runStatus->text().contains(QStringLiteral("Live")));
    QCOMPARE(resultsChart->chart()->series().size(), 2);
    QCOMPARE(resultsChart->chart()->series().front()->property("runId").toULongLong(),
        static_cast<qulonglong>(snapshot));
    QCOMPARE(resultsChart->chart()->series().back()->property("runId").toULongLong(), qulonglong(0));
    auto *snapshotLine = qobject_cast<QtCharts::QLineSeries *>(resultsChart->chart()->series().front());
    resultLine = qobject_cast<QtCharts::QLineSeries *>(resultsChart->chart()->series().back());
    QVERIFY(snapshotLine && resultLine);
    QCOMPARE(snapshotLine->pen().color(), simulation->runPresentation(snapshot).color);
    QCOMPARE(snapshotLine->pen().style(), simulation->runPresentation(snapshot).lineStyle);
    QCOMPARE(resultLine->pen().color(), simulation->runPresentation(0).color);
    QCOMPARE(resultLine->pen().style(), simulation->runPresentation(0).lineStyle);
    QCOMPARE(datasets->count(), 2);
    QCOMPARE(datasets->item(0)->text(), QStringLiteral("Live"));
    QCOMPARE(datasets->item(0)->checkState(), Qt::Checked);
    QVERIFY(!(datasets->item(0)->flags() & Qt::ItemIsUserCheckable));
    QCOMPARE(datasets->item(1)->text(), QStringLiteral("Snapshot1"));

    document->setModelParameterValue(ids.rate, 4.0);
    QTRY_VERIFY(simulation->liveRun()->literalValue(QStringLiteral("rate")).value_or(0.0) == 4.0);
    QTRY_VERIFY(table->item(0, 1) && table->item(0, 1)->text() == QStringLiteral("4"));
    QTRY_VERIFY(qobject_cast<QtCharts::QLineSeries *>(resultsChart->chart()->series().back())->points().last().y() == 4.0);
    QCOMPARE(simulation->runEntries().front().run->series(QStringLiteral("output")).first(), 2.0);
    window.findChild<QAction *>(QStringLiteral("runsCompareAction"))->trigger();
    auto *compareView = resultsDialog->findChild<QTableView *>(QStringLiteral("runsCompareTable"));
    QVERIFY(compareView);
    auto *compareModel = qobject_cast<RunsCompareModel *>(compareView->model());
    QVERIFY(compareModel);
    QCOMPARE(compareModel->headerData(2, Qt::Horizontal).toString(), QStringLiteral("Live"));
    QCOMPARE(compareModel->headerData(3, Qt::Horizontal).toString(), QStringLiteral("Snapshot1"));
    int rateRow = -1;
    for (int row = 0; row < compareModel->rowCount(); ++row) {
        if (compareModel->data(compareModel->index(row, 0)).toString() == QStringLiteral("rate"))
            rateRow = row;
    }
    QVERIFY(rateRow >= 0);
    QCOMPARE(compareModel->data(compareModel->index(rateRow, 2)).toDouble(), 4.0);
    QCOMPARE(compareModel->data(compareModel->index(rateRow, 3)).toDouble(), 2.0);
    QCOMPARE(compareModel->columnCount(), 4);
    liveAction->trigger();
    QTRY_VERIFY(!simulation->liveRun());
    QVERIFY(!snapshotAction->isEnabled());
    QTRY_VERIFY(table->horizontalHeaderItem(1) != nullptr);
    QCOMPARE(table->horizontalHeaderItem(1)->text(), QStringLiteral("Snapshot1"));
    QCOMPARE(table->item(0, 1)->text(), QStringLiteral("2"));
    QCOMPARE(resultsChart->chart()->series().front()->property("runId").toULongLong(),
        static_cast<qulonglong>(simulation->runEntries().front().id));
    QVERIFY(!runStatus->text().contains(QStringLiteral("Live")));
    QCOMPARE(datasets->count(), 1);
    QVERIFY(datasets->item(0)->text().startsWith(QStringLiteral("Snapshot1")));
    QCOMPARE(compareModel->rowCount(), 1);
    QCOMPARE(compareModel->columnCount(), 3);
    document->setModelParameterValue(ids.rate, 5.0);
    QVERIFY(!simulation->liveRun());

    document->replaceDocument(Document());
    QVERIFY(!liveAction->isChecked());
    QVERIFY(!simulation->liveSimulationEnabled());
    QVERIFY(simulation->runEntries().isEmpty());
}

void TestLiveSimulation::canvasLiveVisibilityAndViewport()
{
    MainWindow window;
    window.show();
    QVERIFY(QTest::qWaitForWindowExposed(&window));
    auto *document = window.findChild<DocumentController *>();
    auto *simulation = window.findChild<SimulationController *>();
    auto *scene = window.findChild<DiagramScene *>();
    const ModelIds ids = createModel(*document);
    ChartDefinition::Data data;
    data.variableNameKey = QStringLiteral("output");
    const EntityId firstId = document->createChart(data, QPointF(-300.0, 200.0));
    const EntityId secondId = document->createChart(data, QPointF(300.0, 200.0));
    QVERIFY(firstId != 0 && secondId != 0);
    QList<CanvasChartWidget *> charts = canvasCharts(scene);
    QCOMPARE(charts.size(), 2);
    auto *liveAction = window.findChild<QAction *>(QStringLiteral("liveSimulationAction"));
    liveAction->trigger();
    waitLive(*simulation);
    QTRY_VERIFY(liveSeries(charts[0]) && liveSeries(charts[1]));
    discardDeferredDeletes();
    QCheckBox *firstLive = liveLegendItem(charts[0]);
    QCheckBox *secondLive = liveLegendItem(charts[1]);
    QVERIFY(firstLive && secondLive);
    QVERIFY(firstLive->isChecked() && secondLive->isChecked());
    QCOMPARE(firstLive->toolTip(), liveLegendItem(charts[1])->toolTip());
    QVERIFY(firstLive->toolTip().contains(QStringLiteral("rate = 2")));
    QCOMPARE(liveSeries(charts[0])->pen().style(), simulation->runPresentation(0).lineStyle);
    QCOMPARE(liveSeries(charts[0])->pen().color(), simulation->runPresentation(0).color);
    QCOMPARE(liveSeries(charts[0])->pen().color(), liveSeries(charts[1])->pen().color());

    firstLive->setChecked(false);
    QApplication::processEvents();
    discardDeferredDeletes();
    QVERIFY(!liveSeries(charts[0]));
    QVERIFY(liveSeries(charts[1]));
    charts[1]->chart()->setTimeRange(0.25, 0.75);
    const auto *valueAxis = qobject_cast<QtCharts::QValueAxis *>(
        charts[1]->chart()->chart()->axes(Qt::Vertical).front());
    const QPair<double, double> valueRange(valueAxis->min(), valueAxis->max());
    document->setModelParameterValue(ids.rate, 3.0);
    QTRY_VERIFY(liveSeries(charts[1]) && liveSeries(charts[1])->points().last().y() == 3.0);
    QTRY_VERIFY(!simulation->isBusy());
    QVERIFY(!liveSeries(charts[0]));
    QCOMPARE(charts[1]->chart()->timeRange(), qMakePair(0.25, 0.75));
    valueAxis = qobject_cast<QtCharts::QValueAxis *>(charts[1]->chart()->chart()->axes(Qt::Vertical).front());
    QCOMPARE(qMakePair(valueAxis->min(), valueAxis->max()), valueRange);

    window.findChild<QAction *>(QStringLiteral("snapshotAction"))->trigger();
    QApplication::processEvents();
    discardDeferredDeletes();
    QCOMPARE(simulation->runEntries().size(), 1);
    QVERIFY(liveLegendItem(charts[0]) && !liveLegendItem(charts[0])->isChecked());
    QVERIFY(liveLegendItem(charts[1]) && liveLegendItem(charts[1])->isChecked());
    QCOMPARE(charts[0]->chart()->chart()->series().size(), 1);
    QCOMPARE(charts[1]->chart()->chart()->series().size(), 2);
    QCOMPARE(charts[1]->chart()->chart()->series().back()->property("runId").toULongLong(), qulonglong(0));
    auto *legendContents = charts[1]->findChild<QWidget *>(QStringLiteral("chartRunLegendContents"));
    QVERIFY(legendContents);
    QLayout *legendLayout = legendContents->layout();
    QVERIFY(legendLayout && legendLayout->count() == 2);
    QWidget *firstLegend = legendLayout->itemAt(0)->widget();
    QVERIFY(firstLegend);
    QCOMPARE(firstLegend->objectName(), QStringLiteral("chartLiveLegendItem"));
    QCOMPARE(firstLegend->property("runId").toULongLong(), qulonglong(0));

    const ViewId emptyView = document->createView(QStringLiteral("Empty"));
    QVERIFY(emptyView != 0);
    QVERIFY(document->setActiveViewId(kDefaultViewId));
    charts = canvasCharts(scene);
    QCOMPARE(charts.size(), 2);
    discardDeferredDeletes();
    QVERIFY(liveLegendItem(charts[0]) && !liveLegendItem(charts[0])->isChecked());
    QVERIFY(liveLegendItem(charts[1]) && liveLegendItem(charts[1])->isChecked());
    QCOMPARE(charts[0]->chart()->chart()->series().size(), 1);
    QCOMPARE(charts[1]->chart()->chart()->series().size(), 2);
    liveAction->trigger();
    QTRY_VERIFY(!simulation->liveRun());
    QVERIFY(!liveSeries(charts[0]));
    QVERIFY(!liveSeries(charts[1]));
    QCOMPARE(charts[0]->chart()->chart()->series().size(), 1);
    QCOMPARE(charts[1]->chart()->chart()->series().size(), 1);
}

void TestLiveSimulation::modelParameterAppearanceAndSlider()
{
    MainWindow window;
    window.show();
    QVERIFY(QTest::qWaitForWindowExposed(&window));
    auto *document = window.findChild<DocumentController *>();
    auto *simulation = window.findChild<SimulationController *>();
    auto *scene = window.findChild<DiagramScene *>();
    const ModelIds ids = createModel(*document);
    auto *rateItem = dynamic_cast<VariableItem *>(scene->item(ids.rate));
    auto *outputItem = dynamic_cast<VariableItem *>(scene->item(ids.output));
    QVERIFY(rateItem && outputItem);
    QVERIFY(rateItem->isModelParameter());
    QCOMPARE(rateItem->parameterValue().value_or(0.0), 2.0);
    QVERIFY(!rateItem->valueRect().isEmpty());
    QVERIFY(!outputItem->isModelParameter());
    QVERIFY(outputItem->valueRect().isEmpty());
    QVERIFY(colorPixelCount(*rateItem, diagram_palette::ModelParameterColor) > 0);
    QCOMPARE(colorPixelCount(*outputItem, diagram_palette::ModelParameterColor), 0);

    document->setModelParameterValue(ids.rate, 3.5);
    QCOMPARE(rateItem->parameterValue().value_or(0.0), 3.5);
    QVERIFY(!rateItem->isSelected());
    window.findChild<QAction *>(QStringLiteral("liveSimulationAction"))->trigger();
    waitLive(*simulation);
    scene->clearSelection();
    rateItem->setSelected(true);
    auto *lockAction = window.findChild<QAction *>(QStringLiteral("lockAction"));
    QVERIFY(scene->editingLocked());
    QVERIFY(lockAction->isChecked());
    QVERIFY(!lockAction->isEnabled());
    lockAction->setChecked(false);
    QVERIFY(lockAction->isChecked());
    QVERIFY(scene->editingLocked());
    auto *slider = parameterSlider(scene);
    QVERIFY(slider && slider->isVisible());
    auto *defaultMinimum = slider->parentWidget()->findChild<QLabel *>(QStringLiteral("modelParameterMinimum"));
    auto *defaultMaximum = slider->parentWidget()->findChild<QLabel *>(QStringLiteral("modelParameterMaximum"));
    QVERIFY(defaultMinimum && defaultMaximum);
    QCOMPARE(defaultMinimum->text(), QStringLiteral("0"));
    QCOMPARE(defaultMaximum->text(), QStringLiteral("4"));
    const auto *rate = document->document().findByName("rate");
    QVERIFY(rate && rate->parameterRange());
    QCOMPARE(*rate->parameterRange(), (SimulationRange {0.0, 4.0, 0.02}));
    QVERIFY(document->setParameterRange(ids.rate, SimulationRange {0.0, 10.0, 0.5}));
    QCOMPARE(parameterSlider(scene), slider);
    slider->setValue(7500);
    scene->clearSelection();
    QVERIFY(!rateItem->isSelected());
    QCOMPARE(rateItem->parameterValue().value_or(0.0), 7.5);
    QTRY_VERIFY(simulation->liveRun()->series(QStringLiteral("output")).last() == 7.5);
    QTRY_VERIFY(!simulation->isBusy());
    QCOMPARE(simulation->compilationCount(), quint64(1));
    window.findChild<QAction *>(QStringLiteral("liveSimulationAction"))->trigger();
    QTRY_VERIFY(!simulation->liveRun());
    QVERIFY(lockAction->isEnabled());
    QVERIFY(lockAction->isChecked());
    QVERIFY(scene->editingLocked());
}

}

QObject *createTestLiveSimulation()
{
    return new TestLiveSimulation;
}

#include "TestLiveSimulation.moc"
