#include "DiagramItems.h"
#include "DiagramScene.h"
#include "DocumentController.h"

#include <QApplication>
#include <QElapsedTimer>
#include <QTextStream>

using namespace qds::core;

int main(int argc, char **argv)
{
    QApplication application(argc, argv);
    const int iterations = argc > 1 ? QString(argv[1]).toInt() : 1000;
    if (iterations <= 0)
        return 2;
    DocumentController controller;
    DiagramScene scene(&controller);
    QVector<EntityId> flows;
    for (int index = 0; index < 100; ++index) {
        const EntityId stock = controller.createVariable(ElementKind::Stock, QPointF(0.0, index * 100.0));
        const EntityId cloud = controller.createCloud(QPointF(300.0, index * 100.0));
        const EntityId flow = controller.createFlow(stock, cloud);
        flows.push_back(flow);
        if (index >= 50) {
            ElementSnapshot data = *controller.document().capture(flow);
            data.boundaryCheck->minimum = -1.0;
            controller.applyDefinition(data);
        }
    }
    QTextStream output(stdout);
    output << "operation,iterations,total_ms,per_operation_us,pipelines,arrows,checksum\n";
    QElapsedTimer timer;
    for (int scenario = 0; scenario < 2; ++scenario) {
        quint64 checksum = 0;
        int pipelines = 0;
        int arrows = 0;
        timer.start();
        for (int iteration = 0; iteration < iterations; ++iteration) {
            for (int index = scenario * 50; index < scenario * 50 + 50; ++index) {
                auto *item = dynamic_cast<FlowItem *>(scene.item(flows[index]));
                const QVector<QPainterPath> lines = item->linePaths();
                pipelines += lines.size();
                arrows += item->arrowHead().isEmpty() ? 0 : 1;
                arrows += item->sourceArrowPath().isEmpty() ? 0 : 1;
                checksum += lines.size() * 10 + item->arrowHead().size() + item->sourceArrowPath().elementCount();
            }
        }
        const qint64 elapsed = timer.nsecsElapsed();
        output << (scenario == 0 ? "single_geometry" : "double_geometry") << ',' << iterations << ','
               << elapsed / 1e6 << ',' << elapsed / 1000.0 / iterations << ',' << pipelines << ',' << arrows << ','
               << checksum << '\n';
    }
    quint64 checksum = 0;
    timer.restart();
    for (int iteration = 0; iteration < iterations; ++iteration) {
        const EntityId id = flows[iteration % flows.size()];
        ElementSnapshot data = *controller.document().capture(id);
        const auto *item = dynamic_cast<FlowItem *>(scene.item(id));
        data.boundaryCheck->minimum = item->bidirectional() ? 0.0 : -1.0;
        if (!controller.applyDefinition(data))
            return 3;
        checksum += dynamic_cast<FlowItem *>(scene.item(id))->bidirectional() ? 1 : 0;
    }
    const qint64 elapsed = timer.nsecsElapsed();
    output << "boundary_refresh," << iterations << ',' << elapsed / 1e6 << ',' << elapsed / 1000.0 / iterations
           << ",0,0," << checksum << '\n';
    return 0;
}
