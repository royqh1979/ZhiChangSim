#include "DocumentController.h"

#include <QCoreApplication>
#include <QElapsedTimer>
#include <QTextStream>

using namespace qds::core;

int main(int argc, char **argv)
{
    QCoreApplication application(argc, argv);
    const int count = argc > 1 ? QString(argv[1]).toInt() : 100;
    if (count <= 0)
        return 2;
    QTextStream output(stdout);
    output << "operation,iterations,total_ms,per_operation_us,requested,added,automatic_clouds,connectors,checksum\n";
    QElapsedTimer timer;

    DocumentController controller;
    QVector<EntityId> nodes;
    for (int index = 0; index < 100; ++index) {
        const EntityId id = controller.createVariable(ElementKind::Variable, QPointF(index * 40.0, 0.0));
        nodes.push_back(id);
        if (index > 0)
            controller.createConnector(nodes[index - 1], id);
    }
    const ViewId target = controller.createView(QStringLiteral("Target"));
    controller.setActiveViewId(kDefaultViewId);
    quint64 checksum = 0;
    timer.start();
    for (int iteration = 0; iteration < count; ++iteration) {
        const ProjectionAdditionPlan plan = controller.addToViewPlan(target, nodes);
        if (!plan.issues.isEmpty() || plan.additions.size() != nodes.size() || !plan.automaticClouds.isEmpty())
            return 3;
        checksum += plan.additions.size();
    }
    qint64 elapsed = timer.nsecsElapsed();
    output << "plan_nodes," << count << ',' << elapsed / 1e6 << ',' << elapsed / 1000.0 / count << ','
           << nodes.size() * count << ',' << nodes.size() * count << ",0,0," << checksum << '\n';

    checksum = 0;
    timer.restart();
    for (int iteration = 0; iteration < count; ++iteration) {
        if (!controller.addElementsToView(target, nodes))
            return 4;
        int connectors = 0;
        for (const DocumentElement *element : controller.document().view(target).projectedElements())
            connectors += element->kind() == ElementKind::Connector ? 1 : 0;
        if (connectors != 0 || controller.document().view(target).projectedElements().size() != nodes.size())
            return 5;
        checksum += controller.document().view(target).projectedElements().size();
        controller.undoStack().undo();
    }
    elapsed = timer.nsecsElapsed();
    output << "add_nodes_and_undo," << count << ',' << elapsed / 1e6 << ',' << elapsed / 1000.0 / count << ','
           << nodes.size() * count << ',' << nodes.size() * count << ",0,0," << checksum << '\n';

    DocumentController flowController;
    const EntityId stock = flowController.createVariable(ElementKind::Stock, QPointF(100.0, 100.0));
    const EntityId cloud = flowController.createCloud(QPointF(400.0, 100.0));
    const EntityId flow = flowController.createFlow(stock, cloud);
    flowController.removeProjections({flow, cloud});
    checksum = 0;
    timer.restart();
    for (int iteration = 0; iteration < count; ++iteration) {
        if (!flowController.showFlowInCurrentView(flow, QPointF(300.0, 100.0)))
            return 6;
        const auto &view = flowController.document().view(kDefaultViewId);
        if (!view.isProjected(flow) || !view.isProjected(cloud))
            return 7;
        checksum += 2;
        flowController.undoStack().undo();
    }
    elapsed = timer.nsecsElapsed();
    output << "show_flow_and_undo," << count << ',' << elapsed / 1e6 << ',' << elapsed / 1000.0 / count << ','
           << count << ',' << 2 * count << ',' << count << ",0," << checksum << '\n';
    return 0;
}
