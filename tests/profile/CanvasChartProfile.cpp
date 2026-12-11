#include "CanvasChartWidget.h"
#include "ChartItem.h"
#include "DiagramScene.h"
#include "DiagramView.h"
#include "DocumentController.h"
#include "MainWindow.h"
#include "SimulationController.h"
#include "TimeSeriesChartWidget.h"
#include <io/RunFile.h>

#include <QAction>
#include <QApplication>
#include <QCheckBox>
#include <QElapsedTimer>
#include <QGraphicsProxyWidget>
#include <QMouseEvent>
#include <QSettings>
#include <QTemporaryDir>
#include <QTextStream>

#include <algorithm>
#include <atomic>
#include <cstdlib>
#include <new>

using namespace qds::core;

namespace {

std::atomic<std::size_t> allocationCount {0};
std::atomic<std::size_t> allocationBytes {0};

struct Measurement {
    std::size_t allocations = 0;
    std::size_t bytes = 0;
    int rebuilds = 0;
};

SimulationRun makeRun(int samples)
{
    SimulationRunData data;
    data.name = QStringLiteral("Run");
    data.status = SimulationRunStatus::Completed;
    data.settings = {0.0, static_cast<double>(samples), 1.0, 1.0};
    SimulationRunVariableData variable;
    variable.displayName = QStringLiteral("Stock1");
    variable.nameKey = QStringLiteral("stock1");
    variable.kind = ElementKind::Stock;
    for (int sample = 0; sample <= samples; ++sample) {
        data.times.push_back(sample);
        variable.scalar.push_back(sample);
    }
    data.variables = {std::move(variable)};
    return *SimulationRun::fromData(std::move(data));
}

QList<CanvasChartWidget *> charts(DiagramScene *scene)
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

int rebuildCount(const QList<CanvasChartWidget *> &charts)
{
    int result = 0;
    for (CanvasChartWidget *chart : charts)
        result += chart->seriesRebuildCount();
    return result;
}

int legendCount(const QList<CanvasChartWidget *> &charts)
{
    int result = 0;
    for (CanvasChartWidget *chart : charts)
        result += chart->legendItemCount();
    return result;
}

EntityId firstChartId(DiagramScene *scene)
{
    EntityId result = 0;
    for (QGraphicsItem *graphics : scene->items()) {
        if (auto *chart = qobject_cast<ChartItem *>(graphics->toGraphicsObject())) {
            if (chart->objectName() != QStringLiteral("creationPreview"))
                result = result == 0 ? chart->id() : qMin(result, chart->id());
        }
    }
    return result;
}

int proxyCount(DiagramScene *scene)
{
    int result = 0;
    for (QGraphicsItem *item : scene->items()) {
        if (qgraphicsitem_cast<QGraphicsProxyWidget *>(item))
            ++result;
    }
    return result;
}

int resizeHandleCount(DiagramScene *scene)
{
    int result = 0;
    for (QGraphicsItem *item : scene->items()) {
        if (qobject_cast<ChartResizeHandle *>(item->toGraphicsObject()))
            ++result;
    }
    return result;
}

Measurement start(const QList<CanvasChartWidget *> &charts)
{
    return {allocationCount.load(), allocationBytes.load(), rebuildCount(charts)};
}

void report(const char *operation, int operations, const QElapsedTimer &timer, const Measurement &measurement,
    const QList<CanvasChartWidget *> &charts, DiagramScene *scene, quint64 checksum)
{
    const qint64 elapsed = timer.nsecsElapsed();
    QTextStream out(stdout);
    out << operation << ',' << operations << ',' << QString::number(elapsed / 1e6, 'f', 3) << ','
        << QString::number(operations > 0 ? elapsed / 1000.0 / operations : 0.0, 'f', 3) << ','
        << allocationCount.load() - measurement.allocations << ',' << allocationBytes.load() - measurement.bytes << ','
        << rebuildCount(charts) - measurement.rebuilds << ',' << legendCount(charts) << ',' << proxyCount(scene) << ','
        << resizeHandleCount(scene) << ',' << checksum << '\n';
}

}

void *operator new(std::size_t size)
{
    if (void *memory = std::malloc(size)) {
        allocationCount.fetch_add(1, std::memory_order_relaxed);
        allocationBytes.fetch_add(size, std::memory_order_relaxed);
        return memory;
    }
    throw std::bad_alloc();
}

void *operator new[](std::size_t size)
{
    if (void *memory = std::malloc(size)) {
        allocationCount.fetch_add(1, std::memory_order_relaxed);
        allocationBytes.fetch_add(size, std::memory_order_relaxed);
        return memory;
    }
    throw std::bad_alloc();
}

void operator delete(void *memory) noexcept { std::free(memory); }
void operator delete[](void *memory) noexcept { std::free(memory); }
void operator delete(void *memory, std::size_t) noexcept { std::free(memory); }
void operator delete[](void *memory, std::size_t) noexcept { std::free(memory); }

int main(int argc, char **argv)
{
    QApplication::setAttribute(Qt::AA_DisableHighDpiScaling, true);
    QCoreApplication::setOrganizationName(QStringLiteral("ZhiChangSimProfiles"));
    QCoreApplication::setApplicationName(QStringLiteral("CanvasCharts"));
    QSettings().clear();
    QSettings().setValue(QStringLiteral("session/autoSaveEnabled"), false);
    QApplication application(argc, argv);
    const int chartCount = argc > 1 ? QString::fromLocal8Bit(argv[1]).toInt() : 10;
    const int runCount = argc > 2 ? QString::fromLocal8Bit(argv[2]).toInt() : 200;
    const int samples = argc > 3 ? QString::fromLocal8Bit(argv[3]).toInt() : 100;
    if (chartCount < 2 || runCount < 200 || samples <= 0)
        return 2;
    QTemporaryDir directory;
    if (!directory.isValid())
        return 3;
    MainWindow window;
    auto *document = window.findChild<DocumentController *>();
    auto *simulation = window.findChild<SimulationController *>();
    auto *scene = window.findChild<DiagramScene *>();
    const EntityId stock = document->createVariable(ElementKind::Stock, QPointF());
    simulation->setWorkbenchVariable(stock);
    const QString modelPath = directory.filePath(QStringLiteral("model.qds"));
    simulation->configureDocument(modelPath, false, {});
    const SimulationRun run = makeRun(samples);
    QString error;
    for (int index = 0; index < runCount; ++index) {
        const QString name = QStringLiteral("Run%1").arg(index, 3, 10, QChar('0'));
        const QString path = QDir(simulation->resultsDirectory()).filePath(qds::io::RunFile::encodedFileName(name));
        if (!qds::io::RunFile::write(path, run, &error))
            return 4;
    }
    simulation->refreshRuns();
    for (const RunCatalogEntry &entry : simulation->runEntries()) {
        if (!simulation->setRunLoaded(entry.id, true, &error))
            return 5;
    }
    auto *canvasChart = window.findChild<QAction *>(QStringLiteral("canvasChartAction"));
    auto *view = window.findChild<DiagramView *>();
    if (!canvasChart || !view)
        return 6;
    canvasChart->trigger();
    QTextStream(stdout) << "operation,operations,total_ms,per_operation_us,allocations,allocation_bytes,"
                           "series_rebuilds,legend_items,proxy_widgets,resize_handles,checksum\n";
    QElapsedTimer timer;
    timer.start();
    Measurement measurement = start({});
    for (int index = 0; index < chartCount; ++index) {
        const QPoint position = view->viewport()->rect().center() + QPoint(index * 5, index * 5);
        QMouseEvent press(QEvent::MouseButtonPress, position, view->viewport()->mapToGlobal(position),
            Qt::LeftButton, Qt::LeftButton, Qt::NoModifier);
        QApplication::sendEvent(view->viewport(), &press);
        QMouseEvent release(QEvent::MouseButtonRelease, position, view->viewport()->mapToGlobal(position),
            Qt::LeftButton, Qt::NoButton, Qt::NoModifier);
        QApplication::sendEvent(view->viewport(), &release);
    }
    window.findChild<QAction *>(QStringLiteral("selectAction"))->trigger();
    QList<CanvasChartWidget *> items = charts(scene);
    if (items.size() != chartCount || legendCount(items) != 0)
        return 7;
    const quint64 checksum = chartCount * 1000000ULL + runCount * 1000ULL + samples;
    report("create_charts", chartCount, timer, measurement, items, scene, checksum);
    for (QGraphicsItem *graphics : scene->items()) {
        auto *chart = qobject_cast<ChartItem *>(graphics->toGraphicsObject());
        if (!chart)
            continue;
        const auto *definition = static_cast<const ChartDefinition *>(document->document().find(chart->id()));
        ChartDefinition::Data data = definition->data();
        data.variableNameKey = QStringLiteral("stock1");
        if (!document->setChart(chart->id(), data))
            return 7;
    }
    if (legendCount(items) != chartCount * runCount)
        return 7;
    QApplication::processEvents();
    QCoreApplication::sendPostedEvents(nullptr, QEvent::DeferredDelete);

    CanvasChartWidget *first = items.front();
    CanvasChartWidget *second = items[1];
    QCheckBox *legend = first->findChildren<QCheckBox *>(QStringLiteral("chartRunLegendItem")).front();
    const RunId toggled = legend->property("runId").toULongLong();
    const int firstBefore = first->seriesRebuildCount();
    const int secondBefore = second->seriesRebuildCount();
    timer.restart();
    measurement = start(items);
    legend->setChecked(false);
    QApplication::processEvents();
    QCoreApplication::sendPostedEvents(nullptr, QEvent::DeferredDelete);
    if (first->seriesRebuildCount() != firstBefore + 1 || second->seriesRebuildCount() != secondBefore)
        return 8;
    report("toggle_one", 1, timer, measurement, items, scene, checksum + toggled);

    timer.restart();
    measurement = start(items);
    first->resize(300, first->height());
    QApplication::processEvents();
    if (first->seriesRebuildCount() != firstBefore + 1 || second->seriesRebuildCount() != secondBefore)
        return 9;
    report("reflow_one", 1, timer, measurement, items, scene, checksum + toggled);

    timer.restart();
    measurement = start(items);
    if (!simulation->renameRun(toggled, QStringLiteral("Renamed")))
        return 10;
    QApplication::processEvents();
    QCoreApplication::sendPostedEvents(nullptr, QEvent::DeferredDelete);
    report("rename_run", 1, timer, measurement, items, scene, checksum + toggled);

    const ViewId empty = document->createView(QStringLiteral("Empty"));
    if (!empty)
        return 11;
    timer.restart();
    measurement = start({});
    if (!document->setActiveViewId(kDefaultViewId))
        return 12;
    items = charts(scene);
    if (items.size() != chartCount)
        return 13;
    report("view_restore", 1, timer, measurement, items, scene, checksum + toggled);

    const EntityId configuredId = firstChartId(scene);
    const auto *definition = dynamic_cast<const ChartDefinition *>(document->document().find(configuredId));
    if (!definition)
        return 14;
    ChartDefinition::Data configured = definition->data();
    ChartDefinition::Data resized = configured;
    resized.width += 40.0;
    resized.height += 20.0;
    const Vec2 oldPosition = document->document().view(kDefaultViewId).position(configuredId);
    timer.restart();
    measurement = start(items);
    if (!document->resizeChart(configuredId, resized,
            QPointF(oldPosition.x + 20.0, oldPosition.y + 10.0)))
        return 17;
    report("resize_one", 1, timer, measurement, items, scene, checksum + toggled);
    document->undoStack().undo();

    configured.seriesStyle = ChartDefinition::SeriesStyle::Points;
    timer.restart();
    measurement = start(items);
    if (!document->setChart(configuredId, configured)
        || items.front()->chart()->seriesStyle() != ChartDefinition::SeriesStyle::Points)
        return 15;
    report("style_points_one", 1, timer, measurement, items, scene, checksum + toggled);

    configured.type = ChartDefinition::Type::CausesStrip;
    timer.restart();
    measurement = start(items);
    if (!document->setChart(configuredId, configured)
        || items.front()->chartType() != ChartDefinition::Type::CausesStrip)
        return 16;
    report("type_causes_strip_one", 1, timer, measurement, items, scene, checksum + toggled);
    return 0;
}
