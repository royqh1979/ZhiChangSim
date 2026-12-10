#include "DiagramScene.h"
#include "DocumentController.h"

#include <QApplication>
#include <QElapsedTimer>
#include <QImage>
#include <QPainter>
#include <QTextStream>

using namespace qds::core;

namespace {

void printResult(QTextStream &output, const char *operation, int count, qint64 nanoseconds, int itemCount)
{
    output << operation << ',' << count << ',' << QString::number(nanoseconds / 1e6, 'f', 3) << ','
           << QString::number(nanoseconds / 1000.0 / count, 'f', 3) << ',' << itemCount << '\n';
}

} // namespace

int main(int argc, char **argv)
{
    QApplication::setAttribute(Qt::AA_DisableHighDpiScaling);
    QApplication application(argc, argv);
    const int count = argc > 1 ? qMax(1, QString::fromLocal8Bit(argv[1]).toInt()) : 500;
    QTextStream output(stdout);
    output << "operation,count,total_ms,per_operation_us,scene_items\n";

    QElapsedTimer timer;
    timer.start();
    Document document;
    EntityId first = 0;
    for (int index = 0; index < count; ++index) {
        const EntityId id = document.createLoopIdentifier(kDefaultViewId, LoopKind::Balancing, LoopDirection::Clockwise,
            QStringLiteral("Loop %1").arg(index + 1), {(index % 25) * 150.0, (index / 25) * 110.0});
        if (id == 0)
            return 2;
        if (first == 0)
            first = id;
    }
    const qint64 coreCreation = timer.nsecsElapsed();
    printResult(output, "core_create", count, coreCreation, 0);

    DocumentController controller;
    DiagramScene scene(&controller);
    timer.start();
    controller.replaceDocument(std::move(document));
    const qint64 sceneSync = timer.nsecsElapsed();
    printResult(output, "scene_sync", 1, sceneSync, scene.items().size());

    timer.start();
    constexpr int typeChanges = 20;
    for (int index = 0; index < typeChanges; ++index) {
        const LoopKind kind = index % 2 == 0 ? LoopKind::Reinforcing : LoopKind::Balancing;
        if (!controller.setLoopIdentifier(first, kind, LoopDirection::Clockwise, QStringLiteral("Profile loop")))
            return 3;
    }
    const qint64 renumbering = timer.nsecsElapsed();
    printResult(output, "type_change_and_scene_refresh", typeChanges, renumbering, scene.items().size());

    QImage image(1800, 1200, QImage::Format_ARGB32_Premultiplied);
    image.fill(Qt::white);
    timer.start();
    constexpr int paints = 10;
    for (int index = 0; index < paints; ++index) {
        QPainter painter(&image);
        painter.setRenderHint(QPainter::Antialiasing);
        scene.render(&painter, QRectF(0.0, 0.0, image.width(), image.height()),
            QRectF(-50.0, -50.0, 3750.0, 2250.0));
        painter.end();
    }
    const qint64 painting = timer.nsecsElapsed();
    printResult(output, "full_scene_paint", paints, painting, scene.items().size());
    return 0;
}
