#include "DiagramScene.h"
#include "DiagramView.h"
#include "DocumentController.h"
#include "MainWindow.h"
#include "SimulationController.h"
#include "InteractiveCanvasProfile.h"

#include <QAction>
#include <QApplication>
#include <QElapsedTimer>
#include <QGraphicsProxyWidget>
#include <QImage>
#include <QMouseEvent>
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

    const EntityId hoverId = documents->document().findByName("value0")->id();
    auto *hoverItem = dynamic_cast<VariableItem *>(scene->item(hoverId));
    auto *view = window.findChild<DiagramView *>();
    if (!hoverItem || !view)
        return 7;
    scene->clearSelection();
    hoverItem->setSelected(true);
    const QPointF editPosition = hoverItem->mapToScene(hoverItem->valueRect().center());
    const QPointF outsidePosition = hoverItem->center() + QPointF(0.0, 300.0);
    const auto sendMove = [view](const QPointF &scenePosition) {
        const QPoint point = view->mapFromScene(scenePosition);
        QMouseEvent event(QEvent::MouseMove, point, view->viewport()->mapToGlobal(point),
            Qt::NoButton, Qt::NoButton, Qt::NoModifier);
        QApplication::sendEvent(view->viewport(), &event);
    };
    constexpr int hoverChecks = 1000;
    timer.restart();
    for (int index = 0; index < hoverChecks; ++index)
        sendMove(index % 2 == 0 ? editPosition : outsidePosition);
    const qint64 hoverNs = timer.nsecsElapsed();
    sendMove(editPosition);
    if (view->viewport()->cursor().shape() != Qt::PointingHandCursor)
        return 8;
    QEvent leave(QEvent::Leave);
    QApplication::sendEvent(view, &leave);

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
    out << "variables,steps,updates,advance_ms,render_ms,ns_per_update,geometry_changes,paints,proxy_widgets,hover_checks,hover_ms,ns_per_hover,checksum\n";
    out << variables << ',' << steps << ',' << qds_interactive_canvas_profile::valueUpdates << ','
        << QString::number(advanceNs / 1e6, 'f', 6) << ','
        << QString::number(renderNs / 1e6, 'f', 6) << ','
        << QString::number(advanceNs / double(expectedUpdates), 'f', 3) << ','
        << qds_interactive_canvas_profile::geometryChanges << ','
        << qds_interactive_canvas_profile::paints << ',' << proxies << ','
        << hoverChecks << ',' << QString::number(hoverNs / 1e6, 'f', 6) << ','
        << QString::number(hoverNs / double(hoverChecks), 'f', 3) << ','
        << QString::number(checksum, 'g', 17) << '\n';
    return 0;
}
