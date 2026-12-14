#include "DiagramScene.h"
#include "DocumentController.h"
#include "ModelParameterSlider.h"
#include "SliderGroupItem.h"
#include "SliderGroupWidget.h"
#include <io/DocumentFile.h>

#include <QApplication>
#include <QElapsedTimer>
#include <QGraphicsProxyWidget>
#include <QSettings>
#include <QTemporaryDir>
#include <QTextStream>

#include <atomic>
#include <cstdlib>
#include <new>

using namespace qds::core;

namespace {

std::atomic<std::size_t> allocationCount {0};
std::atomic<std::size_t> allocationBytes {0};

QList<SliderGroupItem *> panels(DiagramScene &scene)
{
    QList<SliderGroupItem *> result;
    for (QGraphicsItem *graphics : scene.items()) {
        if (auto *item = qobject_cast<SliderGroupItem *>(graphics->toGraphicsObject())) {
            if (item->objectName() != QStringLiteral("creationPreview"))
                result.push_back(item);
        }
    }
    std::sort(result.begin(), result.end(), [](const SliderGroupItem *left, const SliderGroupItem *right) {
        return left->id() < right->id();
    });
    return result;
}

int sliderCount(const QList<SliderGroupItem *> &panels)
{
    int result = 0;
    for (const SliderGroupItem *item : panels)
        result += item->widget()->rowCount();
    return result;
}

int refreshCount(const QList<SliderGroupItem *> &panels, int row)
{
    int result = 0;
    for (const SliderGroupItem *item : panels) {
        if (item->widget()->rowCount() > row)
            result += item->widget()->sliderAt(row)->refreshCount();
    }
    return result;
}

int proxyCount(DiagramScene &scene)
{
    int result = 0;
    for (QGraphicsItem *item : scene.items()) {
        if (qgraphicsitem_cast<QGraphicsProxyWidget *>(item))
            ++result;
    }
    return result;
}

int handleCount(DiagramScene &scene)
{
    int result = 0;
    for (QGraphicsItem *item : scene.items()) {
        if (qobject_cast<CanvasResizeHandle *>(item->toGraphicsObject()))
            ++result;
    }
    return result;
}

struct Measurement {
    std::size_t allocations = 0;
    std::size_t bytes = 0;
    int targetRefreshes = 0;
    int otherRefreshes = 0;
};

Measurement measure(const QList<SliderGroupItem *> &panels)
{
    return {allocationCount.load(), allocationBytes.load(), refreshCount(panels, 0), refreshCount(panels, 1)};
}

void report(const char *operation, int operations, const QElapsedTimer &timer, const Measurement &before,
    const QList<SliderGroupItem *> &panels, DiagramScene &scene, quint64 compilationRevision, quint64 checksum)
{
    const Measurement after = measure(panels);
    const qint64 elapsed = timer.nsecsElapsed();
    QTextStream out(stdout);
    out << operation << ',' << operations << ',' << QString::number(elapsed / 1e6, 'f', 3) << ','
        << QString::number(operations > 0 ? elapsed / 1000.0 / operations : 0.0, 'f', 3) << ','
        << after.allocations - before.allocations << ',' << after.bytes - before.bytes << ','
        << after.targetRefreshes - before.targetRefreshes << ',' << after.otherRefreshes - before.otherRefreshes << ','
        << sliderCount(panels) << ',' << proxyCount(scene) << ',' << handleCount(scene) << ','
        << compilationRevision << ',' << checksum << '\n';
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
    QCoreApplication::setApplicationName(QStringLiteral("SliderGroups"));
    QSettings().clear();
    QSettings().setValue(QStringLiteral("session/autoSaveEnabled"), false);
    QApplication application(argc, argv);
    const int panelCount = argc > 1 ? QString::fromLocal8Bit(argv[1]).toInt() : 10;
    const int parametersPerPanel = argc > 2 ? QString::fromLocal8Bit(argv[2]).toInt() : 20;
    const int updates = argc > 3 ? QString::fromLocal8Bit(argv[3]).toInt() : 100;
    if (panelCount < 2 || parametersPerPanel < 2 || updates <= 0)
        return 2;

    DocumentController controller;
    DiagramScene scene(&controller);
    QObject::connect(&controller, &DocumentController::activeViewChanged, &scene,
        [&scene](qds::core::ViewId) { scene.rebuildActiveView(); });
    SliderGroupDefinition::Data data;
    for (int index = 0; index < parametersPerPanel; ++index) {
        const EntityId id = controller.createVariable(ElementKind::Variable, QPointF(index * 180.0, 0.0));
        controller.renameElement(id, QStringLiteral("Input %1").arg(index));
        controller.setEquation(id, "2");
        if (!controller.setModelParameter(id, true))
            return 1;
        data.parameterIds.push_back(id);
    }
    QTextStream(stdout) << "operation,operations,total_ms,per_operation_us,allocations,allocation_bytes,"
                           "target_refreshes,other_refreshes,sliders,proxies,handles,compilation_revisions,checksum\n";
    QElapsedTimer timer;
    timer.start();
    Measurement before = measure({});
    for (int index = 0; index < panelCount; ++index) {
        if (controller.createSliderGroup(data, QPointF(index * 400.0, 300.0)) == 0)
            return 3;
    }
    QList<SliderGroupItem *> items = panels(scene);
    if (items.size() != panelCount || sliderCount(items) != panelCount * parametersPerPanel)
        return 4;
    const quint64 createChecksum = quint64(items.size()) * 100000 + sliderCount(items);
    report("create_panels", panelCount, timer, before, items, scene, controller.compilationRevision(), createChecksum);

    const quint64 compilationRevision = controller.compilationRevision();
    timer.restart();
    before = measure(items);
    for (int index = 0; index < updates; ++index)
        controller.setModelParameterValue(data.parameterIds.front(), index + 3.0);
    if (controller.compilationRevision() != compilationRevision)
        return 5;
    const int expectedRefreshes = updates * panelCount;
    const Measurement afterUpdate = measure(items);
    if (afterUpdate.targetRefreshes - before.targetRefreshes != expectedRefreshes
        || afterUpdate.otherRefreshes != before.otherRefreshes)
        return 6;
    const quint64 updateChecksum = createChecksum + quint64(expectedRefreshes);
    report("update_parameter", updates, timer, before, items, scene, controller.compilationRevision(), updateChecksum);

    timer.restart();
    before = measure(items);
    SliderGroupDefinition::Data resized = data;
    resized.width += 40.0;
    resized.height += 20.0;
    if (!controller.resizeSliderGroup(items.front()->id(), resized, QPointF(350.0, 320.0)))
        return 7;
    if (sliderCount(items) != panelCount * parametersPerPanel)
        return 8;
    report("resize_one", 1, timer, before, items, scene, controller.compilationRevision(), updateChecksum + 1);

    timer.restart();
    before = measure(items);
    before.targetRefreshes = 0;
    before.otherRefreshes = 0;
    const ViewId empty = controller.createView(QStringLiteral("Empty"));
    if (empty == 0 || !controller.setActiveViewId(kDefaultViewId))
        return 9;
    items = panels(scene);
    if (items.size() != panelCount || sliderCount(items) != panelCount * parametersPerPanel
        || refreshCount(items, 0) != 2 * panelCount || refreshCount(items, 1) != 2 * panelCount)
        return 10;
    report("view_restore", 1, timer, before, items, scene, controller.compilationRevision(), updateChecksum + 2);

    timer.restart();
    before = measure(items);
    QString error;
    const QByteArray xml = qds::io::DocumentFile::toXml(controller.document(), {}, &error);
    if (xml.isEmpty())
        return 11;
    Document loaded;
    qds::io::Workspace workspace;
    if (!qds::io::DocumentFile::fromXml(xml, loaded, workspace, &error))
        return 12;
    controller.replaceDocument(std::move(loaded));
    items = panels(scene);
    if (items.size() != panelCount || sliderCount(items) != panelCount * parametersPerPanel)
        return 13;
    quint64 bindingChecksum = 0;
    for (const SliderGroupItem *item : items) {
        const auto *group = static_cast<const SliderGroupDefinition *>(controller.document().find(item->id()));
        bindingChecksum += group->data().parameterIds.size();
    }
    if (bindingChecksum != static_cast<quint64>(panelCount * parametersPerPanel))
        return 14;
    report("qds_roundtrip", 1, timer, before, items, scene, controller.compilationRevision(), bindingChecksum);
    return 0;
}
