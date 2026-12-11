#include "DiagramScene.h"
#include "DiagramView.h"
#include "DocumentController.h"
#include "MainWindow.h"
#include "SimulationController.h"

#include <QApplication>
#include <QDockWidget>
#include <QElapsedTimer>
#include <QLineF>
#include <QSettings>
#include <QTemporaryDir>
#include <QTextStream>
#include <QTabBar>
#include <QToolBar>

#include <atomic>
#include <cstdlib>
#include <new>

using namespace qds::core;

namespace {

std::atomic<std::size_t> allocationCount {0};
std::atomic<std::size_t> allocationBytes {0};

struct NotificationCount {
    int documents = 0;
    int activeViews = 0;
    int resets = 0;
};

struct MeasurementStart {
    qint64 elapsed = 0;
    std::size_t allocations = 0;
    std::size_t bytes = 0;
    NotificationCount notifications;
};

Document makeFixture()
{
    Document document;
    QVector<EntityId> nodes;
    for (int index = 0; index < 100; ++index) {
        const EntityId id = document.createVariable(kDefaultViewId, ElementKind::Variable,
            {(index % 10) * 220.0, (index / 10) * 140.0});
        document.rename(id, QStringLiteral("N%1").arg(index));
        nodes.push_back(id);
    }
    for (int index = 0; index < nodes.size(); ++index) {
        for (int offset = 1; offset <= 5; ++offset)
            document.createConnector(kDefaultViewId, nodes[index], nodes[(index + offset) % nodes.size()]);
    }
    for (int index = 1; index < 5; ++index)
        document.duplicateView(kDefaultViewId);
    return document;
}

quint64 mixText(quint64 state, const QString &text)
{
    for (const QChar character : text) {
        state ^= character.unicode();
        state *= 1099511628211ULL;
    }
    return state;
}

QString elementKey(const Document &document, const DocumentElement &element)
{
    if (const auto *model = dynamic_cast<const ModelElement *>(&element))
        return QStringLiteral("M:") + model->displayName();
    if (const auto *connector = dynamic_cast<const Connector *>(&element)) {
        const auto *from = dynamic_cast<const ModelElement *>(document.find(connector->from()));
        const auto *to = dynamic_cast<const ModelElement *>(document.find(connector->to()));
        return QStringLiteral("C:") + (from ? from->displayName() : QString()) + QStringLiteral("->")
            + (to ? to->displayName() : QString());
    }
    if (const auto *comment = dynamic_cast<const Comment *>(&element))
        return QStringLiteral("T:") + comment->content();
    return QString::number(static_cast<int>(element.kind()));
}

quint64 checksum(const Document &document)
{
    quint64 result = 1469598103934665603ULL;
    for (const ViewDefinition *view : document.views()) {
        result = mixText(result, view->name());
        QStringList entries;
        for (const DocumentElement *element : view->projectedElements()) {
            const ViewProjection &projection = *view->projection(element->id());
            const LayerData *layer = view->findLayer(projection.layerId);
            QString entry = elementKey(document, *element) + QStringLiteral("@")
                + QString::number(projection.position.x, 'g', 17) + QStringLiteral(",")
                + QString::number(projection.position.y, 'g', 17) + QStringLiteral(":")
                + (layer ? layer->name : QString()) + QStringLiteral(":")
                + QString::number(static_cast<int>(projection.route.mode)) + QStringLiteral(":")
                + QString::number(projection.route.manual) + QStringLiteral(":")
                + QString::number(projection.route.locked) + QStringLiteral(":")
                + projection.font.family + QStringLiteral(":") + QString::number(projection.font.pointSize);
            for (const RoutePoint &point : projection.route.controlPoints) {
                entry += QStringLiteral(";") + QString::number(point.relative.x, 'g', 17) + QStringLiteral(",")
                    + QString::number(point.relative.y, 'g', 17) + QStringLiteral(",")
                    + QString::number(point.automatic);
            }
            entries.push_back(entry);
        }
        entries.sort();
        for (const QString &entry : entries)
            result = mixText(result, entry);
    }
    return result;
}

MeasurementStart startMeasurement(const NotificationCount &notifications)
{
    return {0, allocationCount.load(), allocationBytes.load(), notifications};
}

void report(const char *operation, int operations, qint64 elapsedNs, const MeasurementStart &start,
    const NotificationCount &notifications, const DiagramScene &scene, const ViewDefinition &view, quint64 checksum)
{
    const std::size_t allocations = allocationCount.load() - start.allocations;
    const std::size_t bytes = allocationBytes.load() - start.bytes;
    QTextStream output(stdout);
    output << operation << ',' << operations << ',' << QString::number(elapsedNs / 1e6, 'f', 3) << ','
           << QString::number(operations > 0 ? elapsedNs / 1000.0 / operations : 0.0, 'f', 3) << ','
           << allocations << ',' << bytes << ','
           << notifications.documents - start.notifications.documents << ','
           << notifications.activeViews - start.notifications.activeViews << ','
           << notifications.resets - start.notifications.resets << ','
           << scene.items().size() << ',' << view.projectedElements().size() << ',' << checksum << '\n';
}

struct TotalMeasurement {
    qint64 elapsedNs = 0;
    std::size_t allocations = 0;
    std::size_t bytes = 0;
    int documents = 0;
    int activeViews = 0;
    int resets = 0;
};

void accumulate(TotalMeasurement &total, const MeasurementStart &start, qint64 elapsedNs,
    const NotificationCount &notifications)
{
    total.elapsedNs += elapsedNs;
    total.allocations += allocationCount.load() - start.allocations;
    total.bytes += allocationBytes.load() - start.bytes;
    total.documents += notifications.documents - start.notifications.documents;
    total.activeViews += notifications.activeViews - start.notifications.activeViews;
    total.resets += notifications.resets - start.notifications.resets;
}

void reportTotal(const char *operation, int operations, const TotalMeasurement &total,
    const DiagramScene &scene, const ViewDefinition &view, quint64 checksum)
{
    QTextStream output(stdout);
    output << operation << ',' << operations << ',' << QString::number(total.elapsedNs / 1e6, 'f', 3) << ','
           << QString::number(total.elapsedNs / 1000.0 / operations, 'f', 3) << ','
           << total.allocations << ',' << total.bytes << ',' << total.documents << ','
           << total.activeViews << ',' << total.resets << ',' << scene.items().size() << ','
           << view.projectedElements().size() << ',' << checksum << '\n';
}

} // namespace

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
    QCoreApplication::setApplicationName(QStringLiteral("MultiView"));
    QSettings().clear();
    QSettings().setValue(QStringLiteral("session/autoSaveEnabled"), false);
    QApplication application(argc, argv);
    const int iterations = argc > 1 ? qMax(1, QString::fromLocal8Bit(argv[1]).toInt()) : 3;

    Document fixture = makeFixture();
    if (fixture.views().size() != 5)
        return 2;
    int projectionCount = 0;
    int connectorCount = 0;
    for (const DocumentElement &element : fixture.elements())
        connectorCount += element.kind() == ElementKind::Connector ? 1 : 0;
    for (const ViewDefinition *view : fixture.views())
        projectionCount += view->projectedElements().size();
    if (connectorCount != 500 || projectionCount != 3000)
        return 3;

    MainWindow window;
    auto *controller = window.findChild<DocumentController *>();
    auto *simulation = window.findChild<SimulationController *>();
    auto *scene = window.findChild<DiagramScene *>();
    auto *view = window.findChild<DiagramView *>();
    if (!controller || !simulation || !scene || !view)
        return 4;
    NotificationCount notifications;
    QObject::connect(controller, &DocumentController::documentChanged, scene,
        [&notifications](const ChangeNotification &notification) {
            ++notifications.documents;
            notifications.resets += notification.documentReset ? 1 : 0;
        });
    QObject::connect(controller, &DocumentController::activeViewChanged, scene,
        [&notifications](ViewId) { ++notifications.activeViews; });
    controller->replaceDocument(std::move(fixture));
    controller->undoStack().clear();
    const quint64 simulationRevision = controller->simulationRevision();
    const quint64 compilationRevision = controller->compilationRevision();
    const quint64 initialChecksum = checksum(controller->document());

    for (const ViewDefinition *definition : controller->document().views()) {
        controller->setActiveViewId(definition->id());
        view->setZoomFactor(0.8 + definition->id() * 0.1);
        view->centerOn(QPointF(definition->id() * 100.0, definition->id() * 80.0));
    }
    controller->setActiveViewId(kDefaultViewId);

    QTextStream(stdout) << "operation,operations,total_ms,per_operation_us,allocations,allocation_bytes,"
                           "document_notifications,active_notifications,document_resets,scene_items,"
                           "active_view_projections,checksum\n";
    QElapsedTimer timer;
    timer.start();
    MeasurementStart start = startMeasurement(notifications);
    int switches = 0;
    for (int round = 0; round < iterations; ++round) {
        for (const ViewDefinition *definition : controller->document().views()) {
            if (controller->setActiveViewId(definition->id()))
                ++switches;
        }
    }
    const qint64 switchNs = timer.nsecsElapsed();
    report("scene_switch", switches, switchNs, start, notifications, *scene,
        controller->document().view(controller->activeViewId()), checksum(controller->document()));

    window.show();
    controller->setActiveViewId(kDefaultViewId);
    view->setZoomFactor(1.1);
    view->centerOn(QPointF(100.0, 80.0));
    QApplication::processEvents();

    TotalMeasurement duplicate;
    TotalMeasurement close;
    TotalMeasurement undo;
    TotalMeasurement redo;
    ViewId copy = 0;
    bool duplicateViewportsValid = true;
    for (int round = 0; round < iterations; ++round) {
        const double expectedZoom = view->zoomFactor();
        const QPointF expectedCenter = view->mapToScene(view->viewport()->rect().center());
        MeasurementStart lap = startMeasurement(notifications);
        timer.restart();
        copy = controller->duplicateView(kDefaultViewId);
        const qint64 duplicateNs = timer.nsecsElapsed();
        if (copy == 0)
            return 5;
        const QPointF copiedCenter = view->mapToScene(view->viewport()->rect().center());
        duplicateViewportsValid = duplicateViewportsValid && view->zoomFactor() == expectedZoom
            && QLineF(expectedCenter, copiedCenter).length() < 4.0;
        accumulate(duplicate, lap, duplicateNs, notifications);
        lap = startMeasurement(notifications);
        timer.restart();
        if (!controller->deleteView(copy))
            return 6;
        const qint64 closeNs = timer.nsecsElapsed();
        accumulate(close, lap, closeNs, notifications);
        lap = startMeasurement(notifications);
        timer.restart();
        controller->undoStack().undo();
        const qint64 undoNs = timer.nsecsElapsed();
        accumulate(undo, lap, undoNs, notifications);
        lap = startMeasurement(notifications);
        timer.restart();
        controller->undoStack().redo();
        const qint64 redoNs = timer.nsecsElapsed();
        accumulate(redo, lap, redoNs, notifications);
    }
    reportTotal("duplicate_view", iterations, duplicate, *scene,
        controller->document().view(controller->activeViewId()), checksum(controller->document()));
    reportTotal("delete_view", iterations, close, *scene,
        controller->document().view(controller->activeViewId()), checksum(controller->document()));
    reportTotal("delete_undo", iterations, undo, *scene,
        controller->document().view(controller->activeViewId()), checksum(controller->document()));
    reportTotal("delete_redo", iterations, redo, *scene,
        controller->document().view(controller->activeViewId()), checksum(controller->document()));

    window.hide();
    QApplication::processEvents();

    QVector<EntityId> copyIds;
    for (const ModelElement &element : controller->document().model().elements())
        copyIds.push_back(element.id());
    TotalMeasurement copyToView;
    bool copyProjectionsValid = true;
    for (int round = 0; round < iterations; ++round) {
        const ViewId target = controller->createView(QStringLiteral("Copy Target"));
        if (target == 0)
            return 11;
        controller->setActiveViewId(kDefaultViewId);
        MeasurementStart lap = startMeasurement(notifications);
        timer.restart();
        const bool copied = controller->copyElementsToView(target, copyIds);
        const qint64 copyNs = timer.nsecsElapsed();
        accumulate(copyToView, lap, copyNs, notifications);
        copyProjectionsValid = copyProjectionsValid && copied
            && controller->document().view(target).projectedElements().size() == 600
            && controller->activeViewId() == kDefaultViewId;
        if (!controller->deleteView(target))
            return 12;
    }
    reportTotal("copy_to_view", iterations, copyToView, *scene,
        controller->document().view(controller->activeViewId()), checksum(controller->document()));

    const bool viewOperationsValid = controller->document().views().size() == 5
        && duplicateViewportsValid && copyProjectionsValid
        && controller->simulationRevision() == simulationRevision
        && controller->compilationRevision() == compilationRevision && simulation->runs().isEmpty();

    QTemporaryDir directory;
    if (!directory.isValid())
        return 7;
    const QString path = directory.filePath(QStringLiteral("views.qds"));
    start = startMeasurement(notifications);
    timer.restart();
    if (!window.saveFile(path))
        return 8;
    const qint64 saveNs = timer.nsecsElapsed();
    report("qds_save_workspace", 1, saveNs, start, notifications, *scene,
        controller->document().view(controller->activeViewId()), checksum(controller->document()));
    Document parsedDocument;
    qds::io::Workspace parsedWorkspace;
    QString openError;
    start = startMeasurement(notifications);
    timer.restart();
    if (!qds::io::DocumentFile::open(path, parsedDocument, parsedWorkspace, &openError))
        return 9;
    const qint64 parseNs = timer.nsecsElapsed();
    report("qds_parse_file", 1, parseNs, start, notifications, *scene,
        controller->document().view(controller->activeViewId()), checksum(parsedDocument));
    start = startMeasurement(notifications);
    const quint64 beforeOpenSimulationRevision = controller->simulationRevision();
    const quint64 beforeOpenCompilationRevision = controller->compilationRevision();
    timer.restart();
    if (!window.openFile(path))
        return 9;
    const qint64 openNs = timer.nsecsElapsed();
    report("qds_open_workspace", 1, openNs, start, notifications, *scene,
        controller->document().view(controller->activeViewId()), checksum(controller->document()));

    auto *tabs = window.findChild<QTabBar *>(QStringLiteral("viewTabBar"));
    window.show();
    QApplication::processEvents();
    TotalMeasurement maximize;
    TotalMeasurement restoreCanvas;
    bool maximizeValid = tabs != nullptr;
    for (int round = 0; round < iterations && tabs; ++round) {
        MeasurementStart lap = startMeasurement(notifications);
        timer.restart();
        QMetaObject::invokeMethod(tabs, "tabBarDoubleClicked", Qt::DirectConnection,
            Q_ARG(int, tabs->currentIndex()));
        const qint64 maximizeNs = timer.nsecsElapsed();
        bool hidden = true;
        for (QDockWidget *dock : window.findChildren<QDockWidget *>())
            hidden = hidden && !dock->isVisible();
        for (QToolBar *toolBar : window.findChildren<QToolBar *>())
            hidden = hidden && !toolBar->isVisible();
        maximizeValid = maximizeValid && hidden;
        accumulate(maximize, lap, maximizeNs, notifications);
        lap = startMeasurement(notifications);
        timer.restart();
        QMetaObject::invokeMethod(tabs, "tabBarDoubleClicked", Qt::DirectConnection,
            Q_ARG(int, tabs->currentIndex()));
        const qint64 restoreNs = timer.nsecsElapsed();
        accumulate(restoreCanvas, lap, restoreNs, notifications);
    }
    reportTotal("canvas_maximize", iterations, maximize, *scene,
        controller->document().view(controller->activeViewId()), checksum(controller->document()));
    reportTotal("canvas_restore", iterations, restoreCanvas, *scene,
        controller->document().view(controller->activeViewId()), checksum(controller->document()));

    const quint64 finalChecksum = checksum(controller->document());
    const bool valid = viewOperationsValid && maximizeValid && controller->document().views().size() == 5
        && controller->simulationRevision() == beforeOpenSimulationRevision + 1
        && controller->compilationRevision() == beforeOpenCompilationRevision + 1
        && simulation->runs().isEmpty() && finalChecksum == initialChecksum;
    QTextStream(stdout) << "invariant,views=" << controller->document().views().size()
                        << ",projections=" << projectionCount << ",connectors=" << connectorCount
                        << ",simulation_revision=" << controller->simulationRevision()
                        << ",compilation_revision=" << controller->compilationRevision()
                        << ",runs=" << simulation->runs().size() << ",duplicate_viewports=" << duplicateViewportsValid
                        << ",copy_projections=" << copyProjectionsValid
                        << ",view_operations_valid=" << viewOperationsValid
                        << ",valid=" << valid << '\n';
    QSettings().clear();
    return valid ? 0 : 10;
}
