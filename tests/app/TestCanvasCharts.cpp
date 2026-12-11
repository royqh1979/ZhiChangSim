#include "CanvasChartWidget.h"
#include "CausesStripWidget.h"
#include "ChartItem.h"
#include "ChartSettingsDialog.h"
#include "DiagramScene.h"
#include "DiagramView.h"
#include "DocumentController.h"
#include "MainWindow.h"
#include "SimulationController.h"
#include "TimeSeriesChartWidget.h"

#include <QAction>
#include <QChart>
#include <QCheckBox>
#include <QComboBox>
#include <QContextMenuEvent>
#include <QLineSeries>
#include <QMenu>
#include <QScrollArea>
#include <QScrollBar>
#include <QScatterSeries>
#include <QTemporaryDir>
#include <QTimer>
#include <QToolTip>
#include <QXYSeries>
#include <QtTest>

#include <algorithm>

using namespace qds::core;

namespace {

void runAndWait(SimulationController &simulation, const QString &name, bool overwrite = false)
{
    QVERIFY(simulation.start(name, overwrite));
    QTRY_VERIFY(!simulation.isBusy());
    QCOMPARE(simulation.status(), SimulationSessionStatus::Completed);
}

class ChartMenuHandler : public QObject
{
public:
    bool eventFilter(QObject *watched, QEvent *event) override
    {
        auto *menu = qobject_cast<QMenu *>(watched);
        if (!menu || event->type() != QEvent::Show)
            return false;
        seen = true;
        for (QAction *action : menu->actions()) {
            actionTexts.insert(action->text());
            actionEnabled.insert(action->text(), action->isEnabled());
        }
        if (!triggerObjectName.isEmpty()) {
            bool found = false;
            const QList<QAction *> actions = menu->findChildren<QAction *>();
            for (QAction *action : actions) {
                if (action->objectName() == triggerObjectName) {
                    found = true;
                    QTimer::singleShot(0, menu, [menu, action]() {
                        action->trigger();
                        menu->close();
                    });
                    break;
                }
            }
            if (!found)
                QTimer::singleShot(0, menu, &QMenu::close);
        }
        return false;
    }

    bool seen = false;
    QString triggerObjectName;
    QSet<QString> actionTexts;
    QHash<QString, bool> actionEnabled;
};

class ChartSettingsDialogHandler : public QObject
{
public:
    bool eventFilter(QObject *watched, QEvent *event) override
    {
        auto *dialog = qobject_cast<ChartSettingsDialog *>(watched);
        if (!dialog || event->type() != QEvent::Show)
            return false;
        auto *variables = dialog->findChild<QComboBox *>(QStringLiteral("chartVariableCombo"));
        if (!variables)
            return false;
        const int index = variables->findData(nameKey);
        if (index < 0)
            return false;
        variables->setCurrentIndex(index);
        auto *type = dialog->findChild<QComboBox *>(QStringLiteral("chartTypeCombo"));
        auto *style = dialog->findChild<QComboBox *>(QStringLiteral("chartSeriesStyleCombo"));
        if (!type || !style)
            return false;
        type->setCurrentIndex(type->findData(static_cast<int>(chartType)));
        style->setCurrentIndex(style->findData(static_cast<int>(seriesStyle)));
        variableEditable = variables->isEditable();
        handled = true;
        QTimer::singleShot(0, dialog, &QDialog::accept);
        return false;
    }

    QString nameKey;
    ChartDefinition::Type chartType = ChartDefinition::Type::Graph;
    ChartDefinition::SeriesStyle seriesStyle = ChartDefinition::SeriesStyle::Line;
    bool variableEditable = false;
    bool handled = false;
};

void openChartContextMenu(DiagramView *view, ChartItem *item)
{
    const QPoint local = view->mapFromScene(item->scenePos());
    QContextMenuEvent event(QContextMenuEvent::Mouse, local, view->viewport()->mapToGlobal(local));
    QApplication::sendEvent(view->viewport(), &event);
}

QCheckBox *legendItem(CanvasChartWidget *chart, RunId id)
{
    const auto items = chart->findChildren<QCheckBox *>(QStringLiteral("chartRunLegendItem"));
    for (QCheckBox *item : items) {
        if (item->property("runId").toULongLong() == id)
            return item;
    }
    return nullptr;
}

QtCharts::QLineSeries *seriesForRun(CanvasChartWidget *chart, RunId id)
{
    for (QtCharts::QAbstractSeries *abstract : chart->chart()->chart()->series()) {
        if (abstract->property("runId").toULongLong() != id)
            continue;
        return qobject_cast<QtCharts::QLineSeries *>(abstract);
    }
    return nullptr;
}

ChartItem *firstChartItem(DiagramScene *scene)
{
    for (QGraphicsItem *graphics : scene->items()) {
        if (auto *chart = qobject_cast<ChartItem *>(graphics->toGraphicsObject()))
            return chart;
    }
    return nullptr;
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

}

class TestCanvasCharts : public QObject
{
    Q_OBJECT

private slots:
    void independentLegendsAndSessionRestore();
    void qdsRestoresDefinitionButNotRunSelection();
    void emptyStatesAndLockedAnalysis();
    void chartResizeUndo();
    void contextMenuVariableAndType();
    void seriesStylesAndTooltips();
    void titleDrag();
    void literalInputTooltips();
};

void TestCanvasCharts::independentLegendsAndSessionRestore()
{
    MainWindow window;
    window.show();
    QVERIFY(QTest::qWaitForWindowExposed(&window));
    auto *document = window.findChild<DocumentController *>();
    auto *simulation = window.findChild<SimulationController *>();
    auto *scene = window.findChild<DiagramScene *>();
    QVERIFY(document && simulation && scene);
    const EntityId stock = document->createVariable(ElementKind::Stock, QPointF());
    document->setInitialEquation(stock, QStringLiteral("100"));
    document->setSimulationSettings({0.0, 1.0, 1.0, 1.0});
    simulation->setWorkbenchVariable(stock);
    QTemporaryDir directory;
    QVERIFY(directory.isValid());
    simulation->configureDocument(directory.filePath(QStringLiteral("model.qds")), false, {});
    runAndWait(*simulation, QStringLiteral("Base"));
    runAndWait(*simulation, QStringLiteral("Second"));
    QCOMPARE(canvasCharts(scene).size(), 0);
    auto *results = window.findChild<QWidget *>(QStringLiteral("resultsDock"));
    auto *resultGraph = window.findChild<QAction *>(QStringLiteral("graphAction"));
    QVERIFY(results && resultGraph);
    resultGraph->trigger();
    QVERIFY(results->isVisible());
    QCOMPARE(canvasCharts(scene).size(), 0);
    const RunId second = simulation->runEntries()[0].id;
    const RunId base = simulation->runEntries()[1].id;
    auto *lockAction = window.findChild<QAction *>(QStringLiteral("lockAction"));
    if (lockAction->isChecked())
        lockAction->trigger();

    auto *canvasChart = window.findChild<QAction *>(QStringLiteral("canvasChartAction"));
    QVERIFY(canvasChart);
    canvasChart->trigger();
    QList<CanvasChartWidget *> charts = canvasCharts(scene);
    QCOMPARE(charts.size(), 1);
    const int initialRebuilds = charts.front()->seriesRebuildCount();
    canvasChart->trigger();
    charts = canvasCharts(scene);
    QCOMPARE(charts.size(), 2);
    QCOMPARE(charts.front()->seriesRebuildCount(), initialRebuilds);
    CanvasChartWidget *first = charts[0];
    CanvasChartWidget *other = charts[1];
    QCOMPARE(first->legendItemCount(), 2);
    QCOMPARE(other->legendItemCount(), 2);
    QCOMPARE(first->chart()->chart()->series().size(), 2);
    QCOMPARE(other->chart()->chart()->series().size(), 2);
    ChartItem *configuredItem = firstChartItem(scene);
    CanvasChartWidget *configuredWidget = configuredItem->widget();
    CanvasChartWidget *untouchedWidget = configuredWidget == first ? other : first;
    const int configuredRebuilds = configuredWidget->seriesRebuildCount();
    const int untouchedRebuilds = untouchedWidget->seriesRebuildCount();
    ChartDefinition::Data configured = static_cast<const ChartDefinition *>(
        document->document().find(configuredItem->id()))->data();
    configured.seriesStyle = ChartDefinition::SeriesStyle::LinePoints;
    QVERIFY(document->setChart(configuredItem->id(), configured));
    QCOMPARE(configuredWidget->seriesRebuildCount(), configuredRebuilds + 1);
    QCOMPARE(untouchedWidget->seriesRebuildCount(), untouchedRebuilds);
    QVERIFY(configuredWidget->chart()->chart()->title().isEmpty());

    QCheckBox *firstBase = legendItem(first, base);
    QVERIFY(firstBase);
    firstBase->setChecked(false);
    QApplication::processEvents();
    QCoreApplication::sendPostedEvents(nullptr, QEvent::DeferredDelete);
    QCOMPARE(first->chart()->chart()->series().size(), 1);
    QCOMPARE(other->chart()->chart()->series().size(), 2);
    QCOMPARE(simulation->runs().size(), 2);
    QVERIFY(!seriesForRun(first, base));
    QVERIFY(seriesForRun(other, base));
    QCOMPARE(seriesForRun(first, second)->pen().color(), seriesForRun(other, second)->pen().color());

    QVERIFY(simulation->setRunLoaded(base, false));
    QApplication::processEvents();
    QCoreApplication::sendPostedEvents(nullptr, QEvent::DeferredDelete);
    QCOMPARE(first->legendItemCount(), 1);
    QCOMPARE(other->legendItemCount(), 1);
    QVERIFY(simulation->setRunLoaded(base, true));
    QApplication::processEvents();
    QCoreApplication::sendPostedEvents(nullptr, QEvent::DeferredDelete);
    QCOMPARE(first->legendItemCount(), 2);
    QCOMPARE(other->legendItemCount(), 2);
    QVERIFY(!legendItem(first, base)->isChecked());
    QVERIFY(legendItem(other, base)->isChecked());
    QCOMPARE(first->chart()->chart()->series().size(), 1);
    QCOMPARE(other->chart()->chart()->series().size(), 2);

    const QColor baseColor = seriesForRun(other, base)->pen().color();
    QVERIFY(simulation->renameRun(base, QStringLiteral("Renamed")));
    QApplication::processEvents();
    QCoreApplication::sendPostedEvents(nullptr, QEvent::DeferredDelete);
    QCOMPARE(legendItem(first, base)->text(), QStringLiteral("Renamed"));
    QCOMPARE(seriesForRun(other, base)->pen().color(), baseColor);
    const ViewId empty = document->createView(QStringLiteral("Empty"));
    QVERIFY(empty != 0);
    QVERIFY(document->setActiveViewId(kDefaultViewId));
    charts = canvasCharts(scene);
    QCOMPARE(charts.size(), 2);
    first = charts[0];
    other = charts[1];
    QVERIFY(!legendItem(first, base)->isChecked());
    QVERIFY(legendItem(other, base)->isChecked());
    QCOMPARE(first->chart()->chart()->series().size(), 1);
    QCOMPARE(other->chart()->chart()->series().size(), 2);

    runAndWait(*simulation, QStringLiteral("Renamed"), true);
    const RunId replacement = simulation->lastRunId();
    QVERIFY(replacement != base);
    QCOMPARE(first->chart()->chart()->series().size(), 2);
    QCOMPARE(other->chart()->chart()->series().size(), 2);
    QVERIFY(legendItem(first, replacement)->isChecked());

    for (int index = 0; index < 10; ++index)
        runAndWait(*simulation, QStringLiteral("Extra%1").arg(index));
    QCOMPARE(first->legendItemCount(), 12);
    auto *scroll = first->findChild<QScrollArea *>(QStringLiteral("chartRunLegendScroll"));
    QVERIFY(scroll);
    QCOMPARE(scroll->horizontalScrollBarPolicy(), Qt::ScrollBarAlwaysOff);
    QTRY_VERIFY(scroll->verticalScrollBar()->maximum() > 0);
    const int rebuilds = first->seriesRebuildCount();
    first->resize(320, first->height());
    QApplication::processEvents();
    QCOMPARE(first->seriesRebuildCount(), rebuilds);
}

void TestCanvasCharts::qdsRestoresDefinitionButNotRunSelection()
{
    QTemporaryDir directory;
    QVERIFY(directory.isValid());
    const QString path = directory.filePath(QStringLiteral("chart.qds"));
    MainWindow window;
    auto *document = window.findChild<DocumentController *>();
    auto *simulation = window.findChild<SimulationController *>();
    auto *scene = window.findChild<DiagramScene *>();
    const EntityId stock = document->createVariable(ElementKind::Stock, QPointF());
    document->setInitialEquation(stock, QStringLiteral("100"));
    document->setSimulationSettings({0.0, 1.0, 1.0, 1.0});
    simulation->setWorkbenchVariable(stock);
    QVERIFY(window.saveFile(path));
    runAndWait(*simulation, QStringLiteral("Base"));
    auto *lock = window.findChild<QAction *>(QStringLiteral("lockAction"));
    if (lock->isChecked())
        lock->trigger();
    window.findChild<QAction *>(QStringLiteral("canvasChartAction"))->trigger();
    QList<CanvasChartWidget *> charts = canvasCharts(scene);
    QCOMPARE(charts.size(), 1);
    const RunId base = simulation->runEntries().front().id;
    legendItem(charts.front(), base)->setChecked(false);
    QApplication::processEvents();
    QVERIFY(!scene->renderImage().isNull());
    QVERIFY(window.saveFile(path));

    MainWindow reopened;
    QVERIFY(reopened.openFile(path));
    auto *restoredScene = reopened.findChild<DiagramScene *>();
    auto *restoredSimulation = reopened.findChild<SimulationController *>();
    charts = canvasCharts(restoredScene);
    QCOMPARE(charts.size(), 1);
    QCOMPARE(charts.front()->legendItemCount(), 0);
    QVERIFY(restoredSimulation->runs().isEmpty());
    QCOMPARE(restoredSimulation->runEntries().size(), 1);
    const RunId external = restoredSimulation->runEntries().front().id;
    QVERIFY(restoredSimulation->setRunLoaded(external, true));
    QApplication::processEvents();
    QCoreApplication::sendPostedEvents(nullptr, QEvent::DeferredDelete);
    QCOMPARE(charts.front()->legendItemCount(), 1);
    QVERIFY(legendItem(charts.front(), external)->isChecked());
    QCOMPARE(charts.front()->chart()->chart()->series().size(), 1);
}

void TestCanvasCharts::emptyStatesAndLockedAnalysis()
{
    MainWindow window;
    window.show();
    QVERIFY(QTest::qWaitForWindowExposed(&window));
    auto *document = window.findChild<DocumentController *>();
    auto *simulation = window.findChild<SimulationController *>();
    auto *scene = window.findChild<DiagramScene *>();
    const EntityId stock = document->createVariable(ElementKind::Stock, QPointF());
    document->setInitialEquation(stock, QStringLiteral("100"));
    document->setSimulationSettings({0.0, 1.0, 1.0, 1.0});
    simulation->setWorkbenchVariable(0);
    window.findChild<QAction *>(QStringLiteral("canvasChartAction"))->trigger();
    QList<CanvasChartWidget *> charts = canvasCharts(scene);
    QCOMPARE(charts.size(), 1);
    CanvasChartWidget *chart = charts.front();
    QCOMPARE(chart->legendItemCount(), 0);
    QCOMPARE(chart->chart()->chart()->title(), QStringLiteral("Select a variable to plot"));
    ChartItem *chartItem = firstChartItem(scene);
    QVERIFY(chartItem);
    QCOMPARE(chartItem->title(), QStringLiteral("Chart"));
    QVERIFY(!chart->findChild<QWidget *>(QStringLiteral("canvasChartTitle")));
    QVERIFY(!chart->findChild<QWidget *>(QStringLiteral("chartManageRunsButton")));
    ChartDefinition::Data configured = static_cast<const ChartDefinition *>(
        document->document().find(chartItem->id()))->data();
    configured.variableNameKey = static_cast<const ModelElement *>(document->document().find(stock))->nameKey();
    QVERIFY(document->setChart(chartItem->id(), configured));
    QCOMPARE(chartItem->title(), QStringLiteral("Stock1"));

    runAndWait(*simulation, QStringLiteral("Base"));
    const RunId base = simulation->runEntries().front().id;
    QCheckBox *item = legendItem(chart, base);
    QVERIFY(item && item->isChecked());
    item->setChecked(false);
    QApplication::processEvents();
    QCoreApplication::sendPostedEvents(nullptr, QEvent::DeferredDelete);
    QCOMPARE(chart->chart()->chart()->title(), QStringLiteral("All runs are hidden"));
    QCOMPARE(chart->legendItemCount(), 1);
    item = legendItem(chart, base);
    auto *lock = window.findChild<QAction *>(QStringLiteral("lockAction"));
    QVERIFY(lock->isChecked());
    QVERIFY(item->isEnabled());
    item->setChecked(true);
    QApplication::processEvents();
    QCoreApplication::sendPostedEvents(nullptr, QEvent::DeferredDelete);
    QCOMPARE(chart->chart()->chart()->series().size(), 1);
    QCOMPARE(simulation->runs().size(), 1);
}

void TestCanvasCharts::chartResizeUndo()
{
    MainWindow window;
    window.show();
    QVERIFY(QTest::qWaitForWindowExposed(&window));
    auto *document = window.findChild<DocumentController *>();
    auto *simulation = window.findChild<SimulationController *>();
    auto *scene = window.findChild<DiagramScene *>();
    auto *view = window.findChild<DiagramView *>();
    const EntityId stock = document->createVariable(ElementKind::Stock, QPointF());
    simulation->setWorkbenchVariable(stock);
    window.findChild<QAction *>(QStringLiteral("canvasChartAction"))->trigger();
    ChartItem *item = nullptr;
    for (QGraphicsItem *graphics : scene->items()) {
        item = qobject_cast<ChartItem *>(graphics->toGraphicsObject());
        if (item)
            break;
    }
    QVERIFY(item && item->isSelected());
    const EntityId chart = item->id();
    const ChartDefinition::Data original = static_cast<const ChartDefinition *>(document->document().find(chart))->data();
    const QPointF handle = item->mapToScene(QPointF(original.width / 2.0 - 7.0, original.height / 2.0 - 7.0));
    const QPoint start = view->mapFromScene(handle);
    const QPoint finish = view->mapFromScene(handle + QPointF(50.0, 30.0));
    QMouseEvent press(QEvent::MouseButtonPress, start, view->viewport()->mapToGlobal(start),
        Qt::LeftButton, Qt::LeftButton, Qt::NoModifier);
    QApplication::sendEvent(view->viewport(), &press);
    QMouseEvent move(QEvent::MouseMove, finish, view->viewport()->mapToGlobal(finish),
        Qt::NoButton, Qt::LeftButton, Qt::NoModifier);
    QApplication::sendEvent(view->viewport(), &move);
    QMouseEvent release(QEvent::MouseButtonRelease, finish, view->viewport()->mapToGlobal(finish),
        Qt::LeftButton, Qt::NoButton, Qt::NoModifier);
    QApplication::sendEvent(view->viewport(), &release);
    const auto *resized = static_cast<const ChartDefinition *>(document->document().find(chart));
    QTRY_VERIFY(resized->data().width > original.width);
    QCOMPARE(resized->data().height, original.height + 60.0);
    document->undoStack().undo();
    QCOMPARE(static_cast<const ChartDefinition *>(document->document().find(chart))->data(), original);
}

void TestCanvasCharts::contextMenuVariableAndType()
{
    MainWindow window;
    window.show();
    QVERIFY(QTest::qWaitForWindowExposed(&window));
    auto *document = window.findChild<DocumentController *>();
    auto *simulation = window.findChild<SimulationController *>();
    auto *scene = window.findChild<DiagramScene *>();
    auto *view = window.findChild<DiagramView *>();
    const EntityId rate = document->createVariable(ElementKind::Variable, QPointF());
    document->renameElement(rate, QStringLiteral("rate"));
    document->setEquation(rate, QStringLiteral("2"));
    const EntityId output = document->createVariable(ElementKind::Variable, QPointF(200.0, 0.0));
    document->renameElement(output, QStringLiteral("output"));
    document->setEquation(output, QStringLiteral("rate"));
    document->setSimulationSettings({0.0, 1.0, 1.0, 1.0});
    simulation->setWorkbenchVariable(0);
    window.findChild<QAction *>(QStringLiteral("canvasChartAction"))->trigger();
    ChartItem *item = firstChartItem(scene);
    QVERIFY(item);
    QCOMPARE(static_cast<const ChartDefinition *>(document->document().find(item->id()))->data().variableNameKey,
        QString());
    runAndWait(*simulation, QStringLiteral("Base"));
    runAndWait(*simulation, QStringLiteral("Second"));
    auto *lock = window.findChild<QAction *>(QStringLiteral("lockAction"));
    if (lock->isChecked())
        lock->trigger();

    ChartSettingsDialogHandler dialogHandler;
    dialogHandler.nameKey = QStringLiteral("output");
    dialogHandler.chartType = ChartDefinition::Type::CausesStrip;
    dialogHandler.seriesStyle = ChartDefinition::SeriesStyle::LinePoints;
    ChartMenuHandler selectHandler;
    selectHandler.triggerObjectName = QStringLiteral("chartSettingsAction");
    QApplication::instance()->installEventFilter(&dialogHandler);
    QApplication::instance()->installEventFilter(&selectHandler);
    openChartContextMenu(view, item);
    QApplication::instance()->removeEventFilter(&selectHandler);
    QApplication::instance()->removeEventFilter(&dialogHandler);
    QVERIFY(selectHandler.seen);
    QVERIFY(dialogHandler.handled);
    QVERIFY(selectHandler.actionTexts.contains(QStringLiteral("Display properties...")));
    QVERIFY(selectHandler.actionEnabled.value(QStringLiteral("Display properties...")));
    QVERIFY(selectHandler.actionTexts.contains(QStringLiteral("Move to Layer")));
    QVERIFY(selectHandler.actionTexts.contains(QStringLiteral("Copy to Layer")));
    QVERIFY(selectHandler.actionTexts.contains(QStringLiteral("Copy to View")));
    QVERIFY(selectHandler.actionTexts.contains(QStringLiteral("Remove from View")));
    QVERIFY(dialogHandler.variableEditable);
    const ChartDefinition::Data configured = static_cast<const ChartDefinition *>(
        document->document().find(item->id()))->data();
    QCOMPARE(configured.variableNameKey, QStringLiteral("output"));
    QCOMPARE(configured.type, ChartDefinition::Type::CausesStrip);
    QCOMPARE(configured.seriesStyle, ChartDefinition::SeriesStyle::LinePoints);
    document->undoStack().undo();
    QVERIFY(static_cast<const ChartDefinition *>(document->document().find(item->id()))->data().variableNameKey.isEmpty());
    document->undoStack().redo();

    CanvasChartWidget *chart = item->widget();
    QCOMPARE(chart->chartType(), ChartDefinition::Type::CausesStrip);
    QCOMPARE(chart->causesStrip()->charts().size(), 2);
    QCOMPARE(chart->causesStrip()->charts()[0]->chart()->series().size(), 2);
    QCOMPARE(chart->causesStrip()->charts()[1]->chart()->series().size(), 2);
    for (const TimeSeriesChartWidget *strip : chart->causesStrip()->charts()) {
        for (QtCharts::QAbstractSeries *series : strip->chart()->series()) {
            auto *line = qobject_cast<QtCharts::QLineSeries *>(series);
            QVERIFY(line && line->pointsVisible());
        }
    }
    document->undoStack().undo();
    QCOMPARE(chart->chartType(), ChartDefinition::Type::Graph);
    QCOMPARE(chart->chart()->chart()->title(), QStringLiteral("Select a variable to plot"));
    document->undoStack().redo();
    QCOMPARE(chart->chartType(), ChartDefinition::Type::CausesStrip);
}

void TestCanvasCharts::seriesStylesAndTooltips()
{
    MainWindow window;
    auto *document = window.findChild<DocumentController *>();
    auto *simulation = window.findChild<SimulationController *>();
    const EntityId rate = document->createVariable(ElementKind::Variable, QPointF());
    document->renameElement(rate, QStringLiteral("rate"));
    document->setEquation(rate, QStringLiteral("2"));
    const EntityId output = document->createVariable(ElementKind::Variable, QPointF(200.0, 0.0));
    document->renameElement(output, QStringLiteral("output"));
    document->setEquation(output, QStringLiteral("rate"));
    document->setSimulationSettings({0.0, 1.0, 1.0, 1.0});
    simulation->setWorkbenchVariable(output);
    runAndWait(*simulation, QStringLiteral("Base"));
    const SimulationRun run = simulation->runs().front();

    TimeSeriesChartWidget chart;
    chart.setRuns({run}, QStringLiteral("output"));
    auto *line = qobject_cast<QtCharts::QLineSeries *>(chart.chart()->series().front());
    QVERIFY(line && !line->pointsVisible());

    chart.setSeriesStyle(ChartDefinition::SeriesStyle::LinePoints);
    chart.setRuns({run}, QStringLiteral("output"));
    line = qobject_cast<QtCharts::QLineSeries *>(chart.chart()->series().front());
    QVERIFY(line && line->pointsVisible());
    QVERIFY(QMetaObject::invokeMethod(line, "hovered", Qt::DirectConnection,
        Q_ARG(QPointF, QPointF(1.0, 2.0)), Q_ARG(bool, true)));
    QTRY_VERIFY(QToolTip::isVisible());
    QVERIFY(QToolTip::text().contains(QStringLiteral("Base")));
    QVERIFY(QToolTip::text().contains(QStringLiteral("output")));
    QVERIFY(QToolTip::text().contains(QStringLiteral("Time: 1")));
    QVERIFY(QToolTip::text().contains(QStringLiteral("Value: 2")));
    QVERIFY(QMetaObject::invokeMethod(line, "hovered", Qt::DirectConnection,
        Q_ARG(QPointF, QPointF(1.0, 2.0)), Q_ARG(bool, false)));
    QTRY_VERIFY(!QToolTip::isVisible());

    chart.setSeriesStyle(ChartDefinition::SeriesStyle::Points);
    chart.setRuns({run}, QStringLiteral("output"));
    QVERIFY(qobject_cast<QtCharts::QScatterSeries *>(chart.chart()->series().front()));
    QVERIFY(!qobject_cast<QtCharts::QLineSeries *>(chart.chart()->series().front()));
}

void TestCanvasCharts::titleDrag()
{
    MainWindow window;
    window.show();
    QVERIFY(QTest::qWaitForWindowExposed(&window));
    auto *document = window.findChild<DocumentController *>();
    auto *scene = window.findChild<DiagramScene *>();
    auto *view = window.findChild<DiagramView *>();
    auto *simulation = window.findChild<SimulationController *>();
    simulation->setWorkbenchVariable(0);
    window.findChild<QAction *>(QStringLiteral("canvasChartAction"))->trigger();
    ChartItem *item = firstChartItem(scene);
    QVERIFY(item);
    const Vec2 original = document->document().view(kDefaultViewId).position(item->id());
    const QPoint start = view->mapFromScene(item->mapToScene(item->titleRect().center()));
    const QPoint finish = start + QPoint(70, 50);
    QMouseEvent press(QEvent::MouseButtonPress, start, view->viewport()->mapToGlobal(start),
        Qt::LeftButton, Qt::LeftButton, Qt::NoModifier);
    QApplication::sendEvent(view->viewport(), &press);
    QMouseEvent move(QEvent::MouseMove, finish, view->viewport()->mapToGlobal(finish),
        Qt::NoButton, Qt::LeftButton, Qt::NoModifier);
    QApplication::sendEvent(view->viewport(), &move);
    QMouseEvent release(QEvent::MouseButtonRelease, finish, view->viewport()->mapToGlobal(finish),
        Qt::LeftButton, Qt::NoButton, Qt::NoModifier);
    QApplication::sendEvent(view->viewport(), &release);
    const Vec2 moved = document->document().view(kDefaultViewId).position(item->id());
    QVERIFY(moved.x > original.x + 40.0);
    QVERIFY(moved.y > original.y + 20.0);
    document->undoStack().undo();
    QCOMPARE(document->document().view(kDefaultViewId).position(item->id()), original);
}

void TestCanvasCharts::literalInputTooltips()
{
    MainWindow window;
    auto *document = window.findChild<DocumentController *>();
    auto *simulation = window.findChild<SimulationController *>();
    auto *scene = window.findChild<DiagramScene *>();
    const EntityId rate = document->createVariable(ElementKind::Variable, QPointF());
    document->renameElement(rate, QStringLiteral("rate"));
    document->setEquation(rate, QStringLiteral("2"));
    const EntityId output = document->createVariable(ElementKind::Variable, QPointF(200.0, 0.0));
    document->renameElement(output, QStringLiteral("output"));
    document->setEquation(output, QStringLiteral("rate"));
    document->setSimulationSettings({0.0, 1.0, 1.0, 1.0});
    simulation->setWorkbenchVariable(output);
    runAndWait(*simulation, QStringLiteral("Base"));
    document->setEquation(rate, QStringLiteral("3"));
    runAndWait(*simulation, QStringLiteral("Changed"));
    auto *lock = window.findChild<QAction *>(QStringLiteral("lockAction"));
    if (lock->isChecked())
        lock->trigger();
    window.findChild<QAction *>(QStringLiteral("canvasChartAction"))->trigger();
    QList<CanvasChartWidget *> charts = canvasCharts(scene);
    QCOMPARE(charts.size(), 1);
    const RunId base = simulation->runEntries()[1].id;
    const RunId changed = simulation->runEntries()[0].id;
    const QString baseTip = legendItem(charts.front(), base)->toolTip();
    QVERIFY(baseTip.contains(QStringLiteral("rate = 2")));
    QVERIFY(baseTip.contains(QStringLiteral("current: 3")));
    const QString changedTip = legendItem(charts.front(), changed)->toolTip();
    QVERIFY(changedTip.contains(QStringLiteral("rate = 3")));
    QVERIFY(!changedTip.contains(QStringLiteral("current:")));
}

QObject *createTestCanvasCharts()
{
    return new TestCanvasCharts;
}

#include "TestCanvasCharts.moc"
