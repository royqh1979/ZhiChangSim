#include "DiagramScene.h"
#include "DocumentController.h"
#include "MainWindow.h"
#include "SimulationController.h"
#include "InteractiveCanvasProfile.h"

#include <QAction>
#include <QApplication>
#include <QElapsedTimer>
#include <QGraphicsProxyWidget>
#include <QImage>
#include <QPainter>
#include <QTextStream>

#include <cmath>

using namespace qds::core;

int main(int argc, char **argv)
{
    QApplication application(argc, argv);
    const int variables = argc > 1 ? QString(argv[1]).toInt() : 100;
    const int steps = argc > 2 ? QString(argv[2]).toInt() : 200;
    if (variables <= 0 || steps <= 0)
        return 2;
    MainWindow window;
    auto *documents = window.findChild<DocumentController *>();
    auto *simulation = window.findChild<SimulationController *>();
    auto *scene = window.findChild<DiagramScene *>();
    for (int index = 0; index < variables; ++index) {
        const EntityId id = documents->createVariable(ElementKind::Variable,
            QPointF((index % 10) * 180.0, (index / 10) * 100.0));
        documents->renameElement(id, QStringLiteral("value%1").arg(index));
        documents->setEquation(id, QStringLiteral("TIME + %1").arg(index));
        ElementSnapshot snapshot = *documents->document().capture(id);
        snapshot.interactive = index % 2 == 0;
        if (!documents->applyDefinition(snapshot))
            return 3;
    }
    documents->setSimulationSettings({0.0, steps * 0.01, 0.01, 1.0});
    window.findChild<QAction *>("interactiveSimulationAction")->trigger();
    if (!simulation->interactiveSimulationEnabled())
        return 4;

    qds_interactive_canvas_profile::reset();
    QElapsedTimer timer;
    timer.start();
    for (int step = 0; step < steps; ++step) {
        if (!simulation->advanceInteractive(1))
            return 5;
    }
    const qint64 advanceNs = timer.nsecsElapsed();
    QImage image(1000, 800, QImage::Format_ARGB32);
    image.fill(Qt::white);
    QPainter painter(&image);
    timer.restart();
    scene->render(&painter, QRectF(0.0, 0.0, 1000.0, 800.0), scene->contentRect());
    const qint64 renderNs = timer.nsecsElapsed();
    painter.end();

    double checksum = 0.0;
    for (const ModelElement &element : documents->document().model().elements())
        checksum += simulation->interactiveCurrentValue(element.id()).value_or(0.0);
    int proxies = 0;
    for (QGraphicsItem *item : scene->items()) {
        if (qgraphicsitem_cast<QGraphicsProxyWidget *>(item))
            ++proxies;
    }
    const quint64 expectedUpdates = static_cast<quint64>(variables) * steps;
    if (!std::isfinite(checksum) || qds_interactive_canvas_profile::valueUpdates != expectedUpdates)
        return 6;
    QTextStream out(stdout);
    out << "variables,steps,updates,advance_ms,render_ms,ns_per_update,geometry_changes,paints,proxy_widgets,checksum\n";
    out << variables << ',' << steps << ',' << qds_interactive_canvas_profile::valueUpdates << ','
        << QString::number(advanceNs / 1e6, 'f', 6) << ','
        << QString::number(renderNs / 1e6, 'f', 6) << ','
        << QString::number(advanceNs / double(expectedUpdates), 'f', 3) << ','
        << qds_interactive_canvas_profile::geometryChanges << ','
        << qds_interactive_canvas_profile::paints << ',' << proxies << ','
        << QString::number(checksum, 'g', 17) << '\n';
    return 0;
}
