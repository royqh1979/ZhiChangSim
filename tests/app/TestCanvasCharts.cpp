#include "CanvasChartWidget.h"
#include "CausesStripWidget.h"
#include "ChartItem.h"
#include "ChartSettingsDialog.h"
#include "DiagramScene.h"
#include "DiagramView.h"
#include "DocumentController.h"
#include "MainWindow.h"
#include "RunManagerDialog.h"
#include "SimulationController.h"
#include "TimeSeriesChartWidget.h"

#include <QAction>
#include <QChart>
#include <QCheckBox>
#include <QComboBox>
#include <QContextMenuEvent>
#include <QGraphicsProxyWidget>
#include <QLineSeries>
#include <QListWidget>
#include <QMenu>
#include <QMessageBox>
#include <QScrollArea>
#include <QScrollBar>
#include <QSettings>
#include <QScatterSeries>
#include <QTemporaryDir>
#include <QTimer>
#include <QWidgetAction>
#include <QToolBar>
#include <QToolButton>
#include <QToolTip>
#include <QTreeWidget>
#include <QValueAxis>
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
            orderedTexts.push_back(action->text());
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
    QStringList orderedTexts;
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

class ChartWarningHandler : public QObject
{
public:
    bool eventFilter(QObject *watched, QEvent *event) override
    {
        auto *warning = qobject_cast<QMessageBox *>(watched);
        if (!warning || event->type() != QEvent::Show)
            return false;
        seen = true;
        text = warning->text();
        QTimer::singleShot(0, warning, &QMessageBox::accept);
        return false;
    }

    bool seen = false;
    QString text;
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

QtCharts::QLineSeries *seriesForRun(TimeSeriesChartWidget *chart, RunId id)
{
    for (QtCharts::QAbstractSeries *abstract : chart->chart()->series()) {
        if (abstract->property("runId").toULongLong() != id)
            continue;
        return qobject_cast<QtCharts::QLineSeries *>(abstract);
    }
    return nullptr;
}

QtCharts::QLineSeries *seriesForRun(CanvasChartWidget *chart, RunId id)
{
    return seriesForRun(chart->chart(), id);
}

ChartItem *firstChartItem(DiagramScene *scene)
{
    for (QGraphicsItem *graphics : scene->items()) {
        if (auto *chart = qobject_cast<ChartItem *>(graphics->toGraphicsObject())) {
            if (chart->objectName() != QStringLiteral("creationPreview"))
                return chart;
        }
    }
    return nullptr;
}

ChartItem *placeCanvasChart(MainWindow &window)
{
    window.findChild<QAction *>(QStringLiteral("canvasChartAction"))->trigger();
    auto *view = window.findChild<DiagramView *>();
    const QPoint position = view->viewport()->rect().center();
    QMouseEvent move(QEvent::MouseMove, position, view->viewport()->mapToGlobal(position),
        Qt::NoButton, Qt::NoButton, Qt::NoModifier);
    QApplication::sendEvent(view->viewport(), &move);
    QMouseEvent press(QEvent::MouseButtonPress, position, view->viewport()->mapToGlobal(position),
        Qt::LeftButton, Qt::LeftButton, Qt::NoModifier);
    QApplication::sendEvent(view->viewport(), &press);
    QMouseEvent release(QEvent::MouseButtonRelease, position, view->viewport()->mapToGlobal(position),
        Qt::LeftButton, Qt::NoButton, Qt::NoModifier);
    QApplication::sendEvent(view->viewport(), &release);
    window.findChild<QAction *>(QStringLiteral("selectAction"))->trigger();
    auto *scene = window.findChild<DiagramScene *>();
    return firstChartItem(scene);
}

void bindChart(DocumentController *document, ChartItem *item, const QString &nameKey)
{
    QVERIFY(item != nullptr);
    ChartDefinition::Data data = static_cast<const ChartDefinition *>(document->document().find(item->id()))->data();
    data.variableNameKey = nameKey;
    QVERIFY(document->setChart(item->id(), data));
}

QList<CanvasChartWidget *> canvasCharts(DiagramScene *scene)
{
    QList<ChartItem *> items;
    for (QGraphicsItem *graphics : scene->items()) {
        if (auto *chart = qobject_cast<ChartItem *>(graphics->toGraphicsObject())) {
            if (chart->objectName() != QStringLiteral("creationPreview"))
                items.push_back(chart);
        }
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
    void chartCreationToolPreviewAndContinuous();
    void qdsRestoresDefinitionButNotRunSelection();
    void emptyStatesAndLockedAnalysis();
    void chartResizeUndo();
    void resizeHandleCursors();
    void chartSettingsInputValidation();
    void contextMenuVariableAndType();
    void lockedChartSettingsDuringLive();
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
    auto *results = window.findChild<QWidget *>(QStringLiteral("runResultsDialog"));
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
    auto *drawingToolBar = window.findChild<QToolBar *>(QStringLiteral("editToolBar"));
    auto *simulationToolBar = window.findChild<QToolBar *>(QStringLiteral("simulationToolBar"));
    QVERIFY(drawingToolBar && simulationToolBar);
    QVERIFY(drawingToolBar->actions().contains(canvasChart));
    QVERIFY(!simulationToolBar->actions().contains(canvasChart));
    QVERIFY(resultGraph->icon().cacheKey() != canvasChart->icon().cacheKey());
    bindChart(document, placeCanvasChart(window), QStringLiteral("stock1"));
    QList<CanvasChartWidget *> charts = canvasCharts(scene);
    QCOMPARE(charts.size(), 1);
    const int initialRebuilds = charts.front()->seriesRebuildCount();
    bindChart(document, placeCanvasChart(window), QStringLiteral("stock1"));
    charts = canvasCharts(scene);
    QCOMPARE(charts.size(), 2);
    QCOMPARE(charts.front()->seriesRebuildCount(), initialRebuilds);
    CanvasChartWidget *first = charts[0];
    CanvasChartWidget *other = charts[1];
    QCOMPARE(first->legendItemCount(), 2);
    QCOMPARE(other->legendItemCount(), 2);
    QCOMPARE(first->chart()->chart()->series().size(), 2);
    QCOMPARE(other->chart()->chart()->series().size(), 2);
    auto *resultsChart = results->findChild<TimeSeriesChartWidget *>(QStringLiteral("resultsChart"));
    QVERIFY(resultsChart);
    for (RunId id : {base, second}) {
        const RunPresentation presentation = simulation->runPresentation(id);
        QCOMPARE(seriesForRun(resultsChart, id)->pen().color(), presentation.color);
        QCOMPARE(seriesForRun(resultsChart, id)->pen().style(), presentation.lineStyle);
        QCOMPARE(seriesForRun(first, id)->pen().color(), presentation.color);
        QCOMPARE(seriesForRun(first, id)->pen().style(), presentation.lineStyle);
        QCOMPARE(seriesForRun(other, id)->pen().color(), presentation.color);
        QCOMPARE(seriesForRun(other, id)->pen().style(), presentation.lineStyle);
    }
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
    const int firstRebuildsBeforeRename = first->seriesRebuildCount();
    const int otherRebuildsBeforeRename = other->seriesRebuildCount();
    QVERIFY(simulation->renameRun(base, QStringLiteral("Renamed")));
    QApplication::processEvents();
    QCoreApplication::sendPostedEvents(nullptr, QEvent::DeferredDelete);
    QCOMPARE(first->seriesRebuildCount(), firstRebuildsBeforeRename + 1);
    QCOMPARE(other->seriesRebuildCount(), otherRebuildsBeforeRename + 1);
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

void TestCanvasCharts::chartCreationToolPreviewAndContinuous()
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
    auto *action = window.findChild<QAction *>(QStringLiteral("canvasChartAction"));
    action->trigger();
    QCOMPARE(scene->tool(), DiagramScene::Tool::AddChart);
    QCOMPARE(canvasCharts(scene).size(), 0);

    auto *toolBar = window.findChild<QToolBar *>(QStringLiteral("editToolBar"));
    auto *loopButton = window.findChild<QToolButton *>(QStringLiteral("loopToolButton"));
    int loopIndex = -1;
    for (int index = 0; index < toolBar->actions().size(); ++index) {
        if (auto *widget = qobject_cast<QWidgetAction *>(toolBar->actions().at(index));
            widget && widget->defaultWidget() == loopButton)
            loopIndex = index;
    }
    QVERIFY(loopIndex >= 0);
    QCOMPARE(toolBar->actions().at(loopIndex + 1), action);
    auto *removeAction = window.findChild<QAction *>(QStringLiteral("removeFromViewAction"));
    auto *deleteModelAction = window.findChild<QAction *>(QStringLiteral("deleteFromModelAction"));
    QVERIFY(removeAction && deleteModelAction);
    QVERIFY(removeAction->icon().cacheKey() != deleteModelAction->icon().cacheKey());

    const auto send = [view](QEvent::Type type, const QPoint &position, Qt::MouseButton button,
                          Qt::MouseButtons buttons) {
        QMouseEvent event(type, position, view->viewport()->mapToGlobal(position), button, buttons, Qt::NoModifier);
        QApplication::sendEvent(view->viewport(), &event);
    };
    const QPoint first = view->viewport()->rect().center() - QPoint(140, 60);
    send(QEvent::MouseMove, first, Qt::NoButton, Qt::NoButton);
    ChartItem *preview = nullptr;
    for (QGraphicsItem *graphics : scene->items()) {
        auto *candidate = qobject_cast<ChartItem *>(graphics->toGraphicsObject());
        if (candidate && candidate->objectName() == QStringLiteral("creationPreview")) {
            preview = candidate;
            break;
        }
    }
    QVERIFY(preview && preview->isVisible());
    QCOMPARE(preview->opacity(), 0.45);
    QCOMPARE(canvasCharts(scene).size(), 0);
    send(QEvent::MouseButtonPress, first, Qt::LeftButton, Qt::LeftButton);
    send(QEvent::MouseButtonRelease, first, Qt::LeftButton, Qt::NoButton);
    QCOMPARE(canvasCharts(scene).size(), 1);
    QCOMPARE(scene->tool(), DiagramScene::Tool::AddChart);

    const QPoint second = view->viewport()->rect().center() + QPoint(140, 60);
    send(QEvent::MouseMove, second, Qt::NoButton, Qt::NoButton);
    send(QEvent::MouseButtonPress, second, Qt::LeftButton, Qt::LeftButton);
    send(QEvent::MouseButtonRelease, second, Qt::LeftButton, Qt::NoButton);
    QCOMPARE(canvasCharts(scene).size(), 2);
    QCOMPARE(scene->tool(), DiagramScene::Tool::AddChart);
    for (const DocumentElement &element : document->document().elements()) {
        if (element.kind() == ElementKind::Chart)
            QCOMPARE(static_cast<const ChartDefinition &>(element).data().variableNameKey, QString());
    }
    send(QEvent::MouseButtonPress, second, Qt::RightButton, Qt::RightButton);
    send(QEvent::MouseButtonRelease, second, Qt::RightButton, Qt::NoButton);
    QCOMPARE(scene->tool(), DiagramScene::Tool::Select);
    QVERIFY(window.findChild<QAction *>(QStringLiteral("selectAction"))->isChecked());
    QVERIFY(!action->isChecked());
    for (QGraphicsItem *graphics : scene->items()) {
        const QGraphicsObject *object = graphics->toGraphicsObject();
        QVERIFY(!object || object->objectName() != QStringLiteral("creationPreview"));
    }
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
    bindChart(document, placeCanvasChart(window), QStringLiteral("stock1"));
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
    document->setSimulationSettings({5.0, 9.0, 1.0, 1.0});
    simulation->setWorkbenchVariable(0);
    placeCanvasChart(window);
    QList<CanvasChartWidget *> charts = canvasCharts(scene);
    QCOMPARE(charts.size(), 1);
    CanvasChartWidget *chart = charts.front();
    QVERIFY(chart->autoFillBackground());
    QVERIFY(chart->chart()->chart()->isBackgroundVisible());
    QVERIFY(chart->chart()->chart()->isPlotAreaBackgroundVisible());
    QCOMPARE(chart->chart()->chart()->backgroundBrush().color(), chart->palette().color(QPalette::Base));
    QCOMPARE(chart->chart()->chart()->plotAreaBackgroundBrush().color(), chart->palette().color(QPalette::Base));
    QCOMPARE(chart->legendItemCount(), 0);
    QCOMPARE(chart->chart()->chart()->title(), QStringLiteral("Select a variable to plot"));
    ChartItem *chartItem = firstChartItem(scene);
    QVERIFY(chartItem);
    QCOMPARE(chartItem->title(), QStringLiteral("Chart"));
    QVERIFY(!chart->findChild<QWidget *>(QStringLiteral("canvasChartTitle")));
    QVERIFY(!chart->findChild<QWidget *>(QStringLiteral("chartManageRunsButton")));
    ChartDefinition::Data configured = static_cast<const ChartDefinition *>(
        document->document().find(chartItem->id()))->data();
    QCOMPARE(configured.width, 480.0 * 5.0 / 7.0);
    QCOMPARE(configured.height, 360.0 * 5.0 / 7.0);
    configured.variableNameKey = static_cast<const ModelElement *>(document->document().find(stock))->nameKey();
    QVERIFY(document->setChart(chartItem->id(), configured));
    QCOMPARE(chartItem->title(), QStringLiteral("Stock1"));
    QCOMPARE(chart->chart()->chart()->axes(Qt::Horizontal).size(), 1);
    QCOMPARE(chart->chart()->chart()->axes(Qt::Vertical).size(), 1);
    auto *emptyTimeAxis = qobject_cast<QtCharts::QValueAxis *>(chart->chart()->chart()->axes(Qt::Horizontal).front());
    auto *emptyValueAxis = qobject_cast<QtCharts::QValueAxis *>(chart->chart()->chart()->axes(Qt::Vertical).front());
    QVERIFY(emptyTimeAxis && emptyValueAxis);
    QCOMPARE(emptyTimeAxis->min(), 5.0);
    QCOMPARE(emptyTimeAxis->max(), 9.0);
    QCOMPARE(emptyValueAxis->min(), 0.0);
    QCOMPARE(emptyValueAxis->max(), 1.0);
    QGraphicsProxyWidget *proxy = nullptr;
    for (QGraphicsItem *child : chartItem->childItems()) {
        if (auto *candidate = qgraphicsitem_cast<QGraphicsProxyWidget *>(child)) {
            proxy = candidate;
            break;
        }
    }
    QVERIFY(proxy);
    const QRectF proxyGeometry = proxy->geometry();
    QCOMPARE(proxyGeometry.left(), -configured.width / 2.0 + 4.0);
    QCOMPARE(proxyGeometry.right(), configured.width / 2.0 - 4.0);
    QCOMPARE(proxyGeometry.top(), -configured.height / 2.0 + 32.0);
    QCOMPARE(proxyGeometry.bottom(), configured.height / 2.0 - 4.0);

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
    placeCanvasChart(window);
    ChartItem *item = nullptr;
    for (QGraphicsItem *graphics : scene->items()) {
        item = qobject_cast<ChartItem *>(graphics->toGraphicsObject());
        if (item)
            break;
    }
    QVERIFY(item && item->isSelected());
    const EntityId chart = item->id();
    const ChartDefinition::Data original = static_cast<const ChartDefinition *>(document->document().find(chart))->data();
    const Vec2 originalPosition = document->document().view(kDefaultViewId).position(chart);
    const QPointF originalTopLeft(originalPosition.x - original.width / 2.0,
        originalPosition.y - original.height / 2.0);
    const QPointF handle = item->mapToScene(QPointF(original.width / 2.0, original.height / 2.0));
    const QPoint start = view->mapFromScene(handle);
    const QPoint finish = view->mapFromScene(handle + QPointF(50.0, 30.0));
    QMouseEvent press(QEvent::MouseButtonPress, start, view->viewport()->mapToGlobal(start),
        Qt::LeftButton, Qt::LeftButton, Qt::NoModifier);
    QApplication::sendEvent(view->viewport(), &press);
    QCOMPARE(scene->mouseGrabberItem(), item->resizeHandle(ChartResizeHandle::Position::BottomRight));
    QMouseEvent move(QEvent::MouseMove, finish, view->viewport()->mapToGlobal(finish),
        Qt::NoButton, Qt::LeftButton, Qt::NoModifier);
    QApplication::sendEvent(view->viewport(), &move);
    QCOMPARE(view->viewport()->cursor().shape(), Qt::SizeFDiagCursor);
    QMouseEvent release(QEvent::MouseButtonRelease, finish, view->viewport()->mapToGlobal(finish),
        Qt::LeftButton, Qt::NoButton, Qt::NoModifier);
    QApplication::sendEvent(view->viewport(), &release);
    const auto *resized = static_cast<const ChartDefinition *>(document->document().find(chart));
    QTRY_COMPARE(resized->data().width, original.width + 50.0);
    QCOMPARE(resized->data().height, original.height + 30.0);
    const Vec2 resizedPosition = document->document().view(kDefaultViewId).position(chart);
    const QPointF resizedTopLeft(resizedPosition.x - resized->data().width / 2.0,
        resizedPosition.y - resized->data().height / 2.0);
    QCOMPARE(resizedTopLeft, originalTopLeft);
    document->undoStack().undo();
    QCOMPARE(static_cast<const ChartDefinition *>(document->document().find(chart))->data(), original);
    QCOMPARE(document->document().view(kDefaultViewId).position(chart), originalPosition);
    scene->clearSelection();
    item->setSelected(true);

    const QPointF leftHandle = item->mapToScene(QPointF(-original.width / 2.0, 0.0));
    const QPoint leftStart = view->mapFromScene(leftHandle);
    QMouseEvent leftHover(QEvent::MouseMove, leftStart, view->viewport()->mapToGlobal(leftStart),
        Qt::NoButton, Qt::NoButton, Qt::NoModifier);
    QApplication::sendEvent(view->viewport(), &leftHover);
    QTRY_COMPARE(view->viewport()->cursor().shape(), Qt::SizeHorCursor);
    const QPoint leftFinish = view->mapFromScene(leftHandle - QPointF(30.0, 0.0));
    QMouseEvent leftPress(QEvent::MouseButtonPress, leftStart, view->viewport()->mapToGlobal(leftStart),
        Qt::LeftButton, Qt::LeftButton, Qt::NoModifier);
    QApplication::sendEvent(view->viewport(), &leftPress);
    QCOMPARE(scene->mouseGrabberItem(), item->resizeHandle(ChartResizeHandle::Position::Left));
    QVERIFY(item->isResizing());
    QMouseEvent leftMove(QEvent::MouseMove, leftFinish, view->viewport()->mapToGlobal(leftFinish),
        Qt::NoButton, Qt::LeftButton, Qt::NoModifier);
    QApplication::sendEvent(view->viewport(), &leftMove);
    QCOMPARE(view->viewport()->cursor().shape(), Qt::SizeHorCursor);
    QMouseEvent leftRelease(QEvent::MouseButtonRelease, leftFinish, view->viewport()->mapToGlobal(leftFinish),
        Qt::LeftButton, Qt::NoButton, Qt::NoModifier);
    QApplication::sendEvent(view->viewport(), &leftRelease);
    const auto *leftResized = static_cast<const ChartDefinition *>(document->document().find(chart));
    QCOMPARE(leftResized->data().width, original.width + 30.0);
    QCOMPARE(leftResized->data().height, original.height);
    const Vec2 leftPosition = document->document().view(kDefaultViewId).position(chart);
    QCOMPARE(leftPosition.x + leftResized->data().width / 2.0, originalPosition.x + original.width / 2.0);
}

void TestCanvasCharts::resizeHandleCursors()
{
    MainWindow window;
    window.show();
    QVERIFY(QTest::qWaitForWindowExposed(&window));
    auto *scene = window.findChild<DiagramScene *>();
    auto *view = window.findChild<DiagramView *>();
    auto *document = window.findChild<DocumentController *>();
    placeCanvasChart(window);
    ChartItem *item = firstChartItem(scene);
    QVERIFY(item);
    QVERIFY(item->isSelected());
    const ChartDefinition::Data chartData = static_cast<const ChartDefinition *>(document->document().find(item->id()))->data();
    const double halfWidth = chartData.width / 2.0;
    const double halfHeight = chartData.height / 2.0;
    const QVector<QPair<QPointF, Qt::CursorShape>> handles {
        {QPointF(-halfWidth, -halfHeight), Qt::SizeFDiagCursor},
        {QPointF(0.0, -halfHeight), Qt::SizeVerCursor},
        {QPointF(halfWidth, -halfHeight), Qt::SizeBDiagCursor},
        {QPointF(halfWidth, 0.0), Qt::SizeHorCursor},
        {QPointF(halfWidth, halfHeight), Qt::SizeFDiagCursor},
        {QPointF(0.0, halfHeight), Qt::SizeVerCursor},
        {QPointF(-halfWidth, halfHeight), Qt::SizeBDiagCursor},
        {QPointF(-halfWidth, 0.0), Qt::SizeHorCursor}};
    for (const auto &handle : handles) {
        const QPoint local = view->mapFromScene(item->mapToScene(handle.first));
        QMouseEvent hover(QEvent::MouseMove, local, view->viewport()->mapToGlobal(local),
            Qt::NoButton, Qt::NoButton, Qt::NoModifier);
        QApplication::sendEvent(view->viewport(), &hover);
        QTRY_COMPARE(view->viewport()->cursor().shape(), handle.second);
    }
    for (const auto &handle : handles) {
        const QPointF outside = handle.first + QPointF(handle.first.x() == 0.0 ? 0.0 : handle.first.x() > 0.0 ? 4.0 : -4.0,
            handle.first.y() == 0.0 ? 0.0 : handle.first.y() > 0.0 ? 4.0 : -4.0);
        const QPoint local = view->mapFromScene(item->mapToScene(outside));
        QMouseEvent hover(QEvent::MouseMove, local, view->viewport()->mapToGlobal(local),
            Qt::NoButton, Qt::NoButton, Qt::NoModifier);
        QApplication::sendEvent(view->viewport(), &hover);
        QTRY_COMPARE(view->viewport()->cursor().shape(), handle.second);
    }
    const EntityId other = document->createVariable(ElementKind::Variable, QPointF(700.0, 0.0));
    scene->item(other)->setSelected(true);
    QCOMPARE(scene->selectedItems().size(), 2);
    for (const ChartResizeHandle::Position position : {ChartResizeHandle::Position::TopLeft,
             ChartResizeHandle::Position::Top, ChartResizeHandle::Position::TopRight,
             ChartResizeHandle::Position::Right, ChartResizeHandle::Position::BottomRight,
             ChartResizeHandle::Position::Bottom, ChartResizeHandle::Position::BottomLeft,
             ChartResizeHandle::Position::Left})
        QVERIFY(!item->resizeHandle(position)->isVisible());
    const QPoint local = view->mapFromScene(item->mapToScene(QPointF(-halfWidth, -halfHeight)));
    QMouseEvent hover(QEvent::MouseMove, local, view->viewport()->mapToGlobal(local),
        Qt::NoButton, Qt::NoButton, Qt::NoModifier);
    QApplication::sendEvent(view->viewport(), &hover);
    QTRY_COMPARE(view->viewport()->cursor().shape(), Qt::OpenHandCursor);
}

void TestCanvasCharts::chartSettingsInputValidation()
{
    MainWindow window;
    auto *document = window.findChild<DocumentController *>();
    const EntityId output = document->createVariable(ElementKind::Variable, QPointF());
    document->renameElement(output, QStringLiteral("output"));

    ChartSettingsDialog blank(document, {});
    auto *variables = blank.findChild<QComboBox *>(QStringLiteral("chartVariableCombo"));
    QVERIFY(variables && variables->isEditable());
    QCOMPARE(variables->count(), 1);
    QCOMPARE(variables->currentText(), QString());
    blank.accept();
    QCOMPARE(blank.result(), static_cast<int>(QDialog::Accepted));
    QVERIFY(blank.data().variableNameKey.isEmpty());

    ChartSettingsDialog valid(document, {});
    variables = valid.findChild<QComboBox *>(QStringLiteral("chartVariableCombo"));
    variables->setEditText(QStringLiteral("output"));
    valid.accept();
    QCOMPARE(valid.result(), static_cast<int>(QDialog::Accepted));
    QCOMPARE(valid.data().variableNameKey, QStringLiteral("output"));

    ChartSettingsDialog invalid(document, {});
    variables = invalid.findChild<QComboBox *>(QStringLiteral("chartVariableCombo"));
    variables->setEditText(QStringLiteral("missing"));
    ChartWarningHandler warning;
    QApplication::instance()->installEventFilter(&warning);
    invalid.accept();
    QApplication::instance()->removeEventFilter(&warning);
    QVERIFY(warning.seen);
    QVERIFY(warning.text.contains(QStringLiteral("missing")));
    QVERIFY(invalid.result() != QDialog::Accepted);
    invalid.reject();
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
    QVERIFY(document->setModelParameter(rate, true));
    const EntityId output = document->createVariable(ElementKind::Variable, QPointF(200.0, 0.0));
    document->renameElement(output, QStringLiteral("output"));
    document->setEquation(output, QStringLiteral("rate"));
    document->setSimulationSettings({0.0, 1.0, 1.0, 1.0});
    simulation->setWorkbenchVariable(0);
    placeCanvasChart(window);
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
    QVERIFY(!selectHandler.actionTexts.contains(QStringLiteral("Formula editor...")));
    QVERIFY(selectHandler.orderedTexts.indexOf(QStringLiteral("Chart Settings..."))
        < selectHandler.orderedTexts.indexOf(QStringLiteral("Display properties...")));
    QVERIFY(selectHandler.actionTexts.contains(QStringLiteral("Display properties...")));
    QVERIFY(selectHandler.actionEnabled.value(QStringLiteral("Display properties...")));
    QVERIFY(selectHandler.actionTexts.contains(QStringLiteral("Move to Layer")));
    QVERIFY(selectHandler.actionTexts.contains(QStringLiteral("Copy to Layer")));
    QVERIFY(selectHandler.actionTexts.contains(QStringLiteral("Add to View")));
    QVERIFY(selectHandler.actionTexts.contains(QStringLiteral("Remove from View")));
    QVERIFY(!selectHandler.actionTexts.contains(QStringLiteral("Delete from Model...")));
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

    QSettings settings;
    const QString deletePreference = QStringLiteral("editing/canvasDeleteAction");
    const QVariant previousPreference = settings.value(deletePreference);
    settings.setValue(deletePreference, QStringLiteral("ask"));
    const EntityId removed = item->id();
    scene->clearSelection();
    scene->item(removed)->setSelected(true);
    bool deleteChoiceShown = false;
    QTimer promptTimer;
    promptTimer.setSingleShot(true);
    connect(&promptTimer, &QTimer::timeout, scene, [&]() {
        auto *dialog = qobject_cast<QMessageBox *>(QApplication::activeModalWidget());
        if (!dialog || dialog->objectName() != QStringLiteral("canvasDeleteDialog"))
            return;
        deleteChoiceShown = true;
        dialog->reject();
    });
    promptTimer.start(0);
    scene->removeSelected();
    promptTimer.stop();
    settings.setValue(deletePreference, previousPreference);
    QVERIFY(!deleteChoiceShown);
    QVERIFY(!document->document().find(removed));
    QVERIFY(document->document().find(rate));
    QVERIFY(document->document().find(output));
    document->undoStack().undo();
    QVERIFY(document->document().find(removed));
}

void TestCanvasCharts::lockedChartSettingsDuringLive()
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
    QVERIFY(document->setModelParameter(rate, true));
    const EntityId output = document->createVariable(ElementKind::Variable, QPointF(200.0, 0.0));
    document->renameElement(output, QStringLiteral("output"));
    document->setEquation(output, QStringLiteral("rate * 2"));
    document->setSimulationSettings({0.0, 1.0, 1.0, 1.0});
    ChartItem *item = placeCanvasChart(window);
    bindChart(document, item, QStringLiteral("output"));
    CanvasChartWidget *chart = item->widget();
    window.findChild<QAction *>(QStringLiteral("liveSimulationAction"))->trigger();
    QTRY_VERIFY(simulation->liveRun() && !simulation->isBusy());
    QTRY_VERIFY(seriesForRun(chart, 0) != nullptr);
    QCOMPARE(seriesForRun(chart, 0)->points().last().y(), 4.0);
    QVERIFY(scene->editingLocked());
    auto *lockAction = window.findChild<QAction *>(QStringLiteral("lockAction"));
    QVERIFY(lockAction->isChecked() && !lockAction->isEnabled());
    QSignalSpy liveReady(simulation, &SimulationController::liveRunReady);

    ChartSettingsDialogHandler dialogHandler;
    dialogHandler.nameKey = QStringLiteral("rate");
    ChartMenuHandler selectHandler;
    selectHandler.triggerObjectName = QStringLiteral("chartSettingsAction");
    QApplication::instance()->installEventFilter(&dialogHandler);
    QApplication::instance()->installEventFilter(&selectHandler);
    openChartContextMenu(view, item);
    QApplication::instance()->removeEventFilter(&selectHandler);
    QApplication::instance()->removeEventFilter(&dialogHandler);
    QVERIFY(selectHandler.seen);
    QVERIFY(selectHandler.actionEnabled.value(QStringLiteral("Chart Settings...")));
    QVERIFY(dialogHandler.handled);
    const ChartDefinition::Data configured = static_cast<const ChartDefinition *>(
        document->document().find(item->id()))->data();
    QCOMPARE(configured.variableNameKey, QStringLiteral("rate"));
    QApplication::processEvents();
    QCOMPARE(liveReady.count(), 0);
    QVERIFY(seriesForRun(chart, 0));
    QCOMPARE(seriesForRun(chart, 0)->points().last().y(), 2.0);
    QVERIFY(scene->editingLocked());

    document->setModelParameterValue(rate, 3.0);
    QTRY_VERIFY(seriesForRun(chart, 0) && seriesForRun(chart, 0)->points().last().y() == 3.0);
    QTRY_VERIFY(!simulation->isBusy());
    QCOMPARE(simulation->compilationCount(), quint64(1));
}

void TestCanvasCharts::seriesStylesAndTooltips()
{
    MainWindow window;
    auto *document = window.findChild<DocumentController *>();
    auto *simulation = window.findChild<SimulationController *>();
    const EntityId rate = document->createVariable(ElementKind::Variable, QPointF());
    document->renameElement(rate, QStringLiteral("rate"));
    document->setEquation(rate, QStringLiteral("2"));
    QVERIFY(document->setModelParameter(rate, true));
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
    chart.setEmptyAxesVisible(true);
    chart.setRuns({run}, QStringLiteral("missing"));
    QVERIFY(chart.chart()->series().isEmpty());
    auto *emptyTimeAxis = qobject_cast<QtCharts::QValueAxis *>(chart.chart()->axes(Qt::Horizontal).front());
    QVERIFY(emptyTimeAxis);
    QCOMPARE(emptyTimeAxis->min(), run.settings().initialTime());
    QCOMPARE(emptyTimeAxis->max(), run.settings().finalTime());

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
    placeCanvasChart(window);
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
    QCOMPARE(view->viewport()->cursor().shape(), Qt::ClosedHandCursor);
    QMouseEvent release(QEvent::MouseButtonRelease, finish, view->viewport()->mapToGlobal(finish),
        Qt::LeftButton, Qt::NoButton, Qt::NoModifier);
    QApplication::sendEvent(view->viewport(), &release);
    QCOMPARE(view->viewport()->cursor().shape(), Qt::OpenHandCursor);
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
    QVERIFY(document->setModelParameter(rate, true));
    const EntityId lookup = document->createLookup(QPointF(0.0, 150.0));
    document->renameElement(lookup, QStringLiteral("scale"));
    const auto baseDefinition = LookupDefinition::create({0.0, 1.0}, {2.0, 2.0}, LookupKind::Continuous);
    const auto highDefinition = LookupDefinition::create({0.0, 1.0}, {3.0, 3.0}, LookupKind::Continuous);
    const auto alternatives = baseDefinition && highDefinition
        ? LookupAlternatives::create({LookupAlternative(QStringLiteral("base"), QStringLiteral("Base"), *baseDefinition),
              LookupAlternative(QStringLiteral("high"), QStringLiteral("High"), *highDefinition)}, QStringLiteral("base"))
        : std::nullopt;
    QVERIFY(alternatives && document->setLookupAlternatives(lookup, *alternatives));
    QVERIFY(document->setModelParameter(lookup, true));
    const EntityId output = document->createVariable(ElementKind::Variable, QPointF(200.0, 0.0));
    document->renameElement(output, QStringLiteral("output"));
    document->setEquation(output, QStringLiteral("rate * scale(0)"));
    document->setSimulationSettings({0.0, 1.0, 1.0, 1.0});
    simulation->setWorkbenchVariable(output);
    runAndWait(*simulation, QStringLiteral("Base"));
    document->setEquation(rate, QStringLiteral("3"));
    document->setModelParameterChoice(lookup, QStringLiteral("high"));
    runAndWait(*simulation, QStringLiteral("Changed"));
    auto *lock = window.findChild<QAction *>(QStringLiteral("lockAction"));
    if (lock->isChecked())
        lock->trigger();
    bindChart(document, placeCanvasChart(window), QStringLiteral("output"));
    QList<CanvasChartWidget *> charts = canvasCharts(scene);
    QCOMPARE(charts.size(), 1);
    const RunId base = simulation->runEntries()[1].id;
    const RunId changed = simulation->runEntries()[0].id;
    const QString baseTip = legendItem(charts.front(), base)->toolTip();
    QVERIFY(baseTip.contains(QStringLiteral("rate = 2")));
    QVERIFY(baseTip.contains(QStringLiteral("current: 3")));
    QVERIFY(baseTip.contains(QStringLiteral("Lookup parameters")));
    QVERIFY(baseTip.contains(QStringLiteral("scale = Base")));
    QVERIFY(baseTip.contains(QStringLiteral("current: High")));
    const QString changedTip = legendItem(charts.front(), changed)->toolTip();
    QVERIFY(changedTip.contains(QStringLiteral("rate = 3")));
    QVERIFY(changedTip.contains(QStringLiteral("scale = High")));
    QVERIFY(!changedTip.contains(QStringLiteral("current:")));

    auto *datasets = window.findChild<QListWidget *>(QStringLiteral("datasetsList"));
    QVERIFY(datasets);
    bool foundBaseDataset = false;
    for (int row = 0; row < datasets->count(); ++row) {
        QListWidgetItem *item = datasets->item(row);
        if (item->data(Qt::UserRole).toULongLong() != base)
            continue;
        foundBaseDataset = true;
        QVERIFY(item->toolTip().contains(QStringLiteral("scale = Base")));
        QVERIFY(item->toolTip().contains(QStringLiteral("current: High")));
    }
    QVERIFY(foundBaseDataset);

    RunManagerDialog manager(simulation);
    auto *managerTable = manager.findChild<QTreeWidget *>(QStringLiteral("runManagerTable"));
    QVERIFY(managerTable);
    bool foundBaseManager = false;
    for (int row = 0; row < managerTable->topLevelItemCount(); ++row) {
        QTreeWidgetItem *item = managerTable->topLevelItem(row);
        if (item->text(0) != QStringLiteral("Base"))
            continue;
        foundBaseManager = true;
        QVERIFY(item->toolTip(0).contains(QStringLiteral("Lookup parameters")));
        QVERIFY(item->toolTip(0).contains(QStringLiteral("scale = Base")));
    }
    QVERIFY(foundBaseManager);
}

QObject *createTestCanvasCharts()
{
    return new TestCanvasCharts;
}

#include "TestCanvasCharts.moc"
