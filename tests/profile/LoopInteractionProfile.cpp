#include "DiagramScene.h"
#include "DocumentController.h"

#include <QApplication>
#include <QElapsedTimer>
#include <QTextStream>

using namespace qds::core;

namespace {

void printResult(const char *operation, int count, qint64 nanoseconds, int items, qulonglong checksum)
{
    QTextStream(stdout) << operation << ',' << count << ',' << nanoseconds / 1e6 << ','
                        << nanoseconds / 1000.0 / count << ',' << items << ',' << checksum << "\n";
}

} // namespace

int main(int argc, char **argv)
{
    QApplication::setAttribute(Qt::AA_DisableHighDpiScaling, true);
    QApplication application(argc, argv);
    const int iterations = argc > 1 ? QString::fromLocal8Bit(argv[1]).toInt() : 100;
    if (iterations <= 0)
        return 1;

    DocumentController controller;
    DiagramScene scene(&controller);
    QVector<EntityId> variables;
    variables.reserve(500);
    for (int index = 0; index < 500; ++index) {
        const EntityId id = controller.createVariable(ElementKind::Variable,
            QPointF((index % 25) * 160.0, (index / 25) * 100.0));
        controller.renameElement(id, QStringLiteral("V%1").arg(index, 3, 10, QChar('0')));
        variables.push_back(id);
    }
    ModelLoop loop;
    for (int index = 0; index < variables.size(); ++index) {
        const EntityId source = variables[index];
        const EntityId target = variables[(index + 1) % variables.size()];
        loop.path.push_back(source);
        loop.links.push_back({source, target, LoopPolarity::Positive});
        if (index % 2 == 0)
            controller.createConnector(source, target, ConnectorPolarity::Positive);
    }
    const int connectorCount = 250;

    QElapsedTimer timer;
    qulonglong createChecksum = 0;
    int highlightCount = 0;
    timer.start();
    for (int iteration = 0; iteration < iterations; ++iteration) {
        scene.highlightCausalLinks(loop.links);
        highlightCount = scene.linkHighlightCount();
        createChecksum += highlightCount;
    }
    printResult("highlight_create", iterations, timer.nsecsElapsed(), highlightCount, createChecksum);

    qulonglong clearChecksum = 0;
    timer.restart();
    for (int iteration = 0; iteration < iterations; ++iteration) {
        scene.clearLinkHighlights();
        clearChecksum += scene.linkHighlightCount();
        scene.highlightCausalLinks(loop.links);
    }
    printResult("highlight_clear", iterations, timer.nsecsElapsed(), scene.linkHighlightCount(), clearChecksum);

    qulonglong selectChecksum = 0;
    int selectedCount = 0;
    timer.restart();
    for (int iteration = 0; iteration < iterations; ++iteration) {
        QString message;
        scene.selectLoop(loop, &message);
        selectedCount = scene.selectedElementIds().size();
        selectChecksum += selectedCount;
    }
    printResult("select_loop", iterations, timer.nsecsElapsed(), selectedCount, selectChecksum);

    const bool valid = highlightCount == 1000 && createChecksum == static_cast<qulonglong>(1000) * iterations
        && clearChecksum == 0 && selectedCount == 750 && selectChecksum == static_cast<qulonglong>(750) * iterations
        && scene.canSelectLoopLink(loop.links.front()) && !scene.canSelectLoopLink(loop.links.back())
        && controller.undoStack().count() == 500 + 500 + connectorCount;
    if (!valid) {
        QTextStream(stderr) << "validation failed: highlights=" << highlightCount << ", selected=" << selectedCount
                            << ", commands=" << controller.undoStack().count() << "\n";
        return 2;
    }
    scene.clearLinkHighlights();
    return 0;
}
