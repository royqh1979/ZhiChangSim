#include "DiagramItems.h"
#include "DiagramScene.h"
#include "DocumentController.h"

#include <QApplication>
#include <QElapsedTimer>
#include <QGraphicsSceneContextMenuEvent>
#include <QMenu>
#include <QTextStream>
#include <QTimer>

using namespace qds::core;

int main(int argc, char **argv)
{
    QApplication::setAttribute(Qt::AA_DisableHighDpiScaling);
    QApplication application(argc, argv);
    const int iterations = argc > 1 ? qMax(1, QString::fromLocal8Bit(argv[1]).toInt()) : 100;
    DocumentController controller;
    DiagramScene scene(&controller);
    const EntityId source = controller.createVariable(ElementKind::Stock, QPointF());
    const EntityId target = controller.createVariable(ElementKind::Variable, QPointF(240.0, 0.0));
    const EntityId connector = controller.createConnector(source, target);
    auto *arrow = dynamic_cast<ArrowItem *>(scene.item(connector));
    if (!arrow)
        return 2;

    qint64 totalNanoseconds = 0;
    int topLevelRouteActions = 0;
    int nestedRouteActions = 0;
    int modeActions = 0;
    for (int index = 0; index < iterations; ++index) {
        QElapsedTimer iteration;
        iteration.start();
        QTimer::singleShot(0, &scene, [&]() {
            auto *menu = qobject_cast<QMenu *>(QApplication::activePopupWidget());
            if (!menu)
                return;
            QMenu *routeMenu = nullptr;
            for (QAction *action : menu->actions()) {
                if (action->text() == QStringLiteral("Reset automatic route")
                    || action->text() == QStringLiteral("Lock route"))
                    ++topLevelRouteActions;
                if (action->text() == QStringLiteral("Route type"))
                    routeMenu = action->menu();
            }
            if (routeMenu) {
                nestedRouteActions += routeMenu->actions().size();
                for (QAction *action : routeMenu->actions()) {
                    if (action->text() == QStringLiteral("Straight") || action->text() == QStringLiteral("Orthogonal")
                        || action->text() == QStringLiteral("Bezier"))
                        ++modeActions;
                }
            }
            menu->close();
        });
        QGraphicsSceneContextMenuEvent event(QEvent::GraphicsSceneContextMenu);
        event.setReason(QGraphicsSceneContextMenuEvent::Mouse);
        event.setScenePos(arrow->geometryPath().pointAtPercent(0.5));
        event.setScreenPos(QPoint(100, 100));
        QApplication::sendEvent(&scene, &event);
        totalNanoseconds += iteration.nsecsElapsed();
        scene.clearSelection();
    }

    QTextStream output(stdout);
    output << "operation,count,total_ms,per_operation_us,top_level_route_actions,nested_route_actions,mode_actions\n";
    output << "route_context_menu," << iterations << ',' << QString::number(totalNanoseconds / 1e6, 'f', 3) << ','
           << QString::number(totalNanoseconds / 1000.0 / iterations, 'f', 3) << ','
           << topLevelRouteActions << ',' << nestedRouteActions << ',' << modeActions << '\n';
    return topLevelRouteActions == 0 && nestedRouteActions == iterations * 5 && modeActions == iterations * 3 ? 0 : 3;
}
