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
    QVector<EntityId> connectors;
    connectors.reserve(count);
    for (int index = 0; index < count; ++index) {
        const double x = (index % 25) * 150.0;
        const double y = (index / 25) * 110.0;
        const EntityId source = document.createVariable(kDefaultViewId, ElementKind::Variable, {x, y});
        const EntityId target = document.createVariable(kDefaultViewId, ElementKind::Variable, {x + 60.0, y});
        const ConnectorPolarity polarity = index % 2 == 0 ? ConnectorPolarity::Positive : ConnectorPolarity::Negative;
        const EntityId connector = document.createConnector(kDefaultViewId,source, target, polarity);
        if (connector == 0 || !document.setConnectorAnnotations(connector, polarity, true))
            return 2;
        connectors.push_back(connector);
    }
    const qint64 coreCreation = timer.nsecsElapsed();
    printResult(output, "core_create_annotated_connectors", count, coreCreation, 0);

    DocumentController controller;
    DiagramScene scene(&controller);
    timer.start();
    controller.replaceDocument(std::move(document));
    const qint64 sceneSync = timer.nsecsElapsed();
    printResult(output, "scene_sync", 1, sceneSync, scene.items().size());

    timer.start();
    const int changes = qMin(100, count);
    for (int index = 0; index < changes; ++index) {
        const EntityId id = connectors[index];
        const auto *connector = static_cast<const Connector *>(controller.document().find(id));
        const ConnectorPolarity polarity = connector->polarity() == ConnectorPolarity::Positive
            ? ConnectorPolarity::Negative : ConnectorPolarity::Positive;
        if (!controller.setConnectorAnnotations(id, polarity, false))
            return 3;
    }
    const qint64 annotationChanges = timer.nsecsElapsed();
    printResult(output, "annotation_change_and_scene_refresh", changes, annotationChanges, scene.items().size());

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
