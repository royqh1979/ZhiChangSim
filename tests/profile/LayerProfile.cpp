#include "DiagramScene.h"
#include "DocumentController.h"
#include "LayerPanel.h"

#include <QApplication>
#include <QElapsedTimer>
#include <QListWidget>
#include <QTextStream>
#include <QToolButton>

#include <algorithm>

using namespace qds::core;

namespace {

void report(const char *name, int operations, qint64 elapsedNs, int elements, int layers, int analysisItems)
{
    QTextStream(stdout) << name << ',' << operations << ',' << elapsedNs / 1e6 << ','
                        << (operations > 0 ? elapsedNs / 1000.0 / operations : 0.0) << ','
                        << elements << ',' << layers << ',' << analysisItems << '\n';
}

} // namespace

int main(int argc, char **argv)
{
    QApplication::setAttribute(Qt::AA_DisableHighDpiScaling, true);
    QApplication application(argc, argv);
    DocumentController controller;
    int documentResets = 0;
    DiagramScene scene(&controller);
    QObject::connect(&controller, &DocumentController::documentChanged, &scene,
        [&documentResets](const ChangeNotification &notification) {
            if (notification.documentReset)
                ++documentResets;
        });

    QVector<EntityId> nodes;
    for (int index = 0; index < 500; ++index)
        nodes.push_back(controller.createVariable(ElementKind::Variable, {(index % 25) * 180.0, (index / 25) * 120.0}));
    QVector<EntityId> connectors;
    for (int index = 0; index < nodes.size(); ++index)
        connectors.push_back(controller.createConnector(nodes[index], nodes[(index + 1) % nodes.size()]));

    QVector<LayerId> layers {kDefaultLayerId};
    for (int index = 1; index < 100; ++index)
        layers.push_back(controller.createLayer(QStringLiteral("Layer %1").arg(index + 1)));
    for (int index = 0; index < nodes.size(); ++index)
        controller.setElementsLayer({nodes[index], connectors[index]}, layers[index % layers.size()]);
    controller.undoStack().clear();
    const quint64 simulationRevision = controller.simulationRevision();
    const quint64 compilationRevision = controller.compilationRevision();
    if (scene.sceneLayerCount() != 100)
        return 2;

    QElapsedTimer timer;
    timer.start();
    int visibilityOperations = 0;
    for (LayerId layer : layers) {
        controller.setLayerState(layer, false, true, false);
        controller.setLayerState(layer, true, true, false);
        visibilityOperations += 2;
    }
    const qint64 visibilityNs = timer.nsecsElapsed();

    timer.restart();
    int reorderOperations = 0;
    for (int round = 0; round < 100; ++round) {
        const LayerId id = layers[round % layers.size()];
        const int current = controller.document().view(kDefaultViewId).layerIndex(id);
        const int target = current == 0 ? controller.document().view(kDefaultViewId).layers().size() - 1 : 0;
        if (controller.moveLayer(id, target))
            ++reorderOperations;
    }
    const qint64 reorderNs = timer.nsecsElapsed();

    timer.restart();
    scene.selectAllItems();
    const qint64 selectionNs = timer.nsecsElapsed();
    const int selected = scene.selectedElementIds().size();
    scene.clearSelection();

    QVector<LoopLink> links;
    for (int index = 0; index < nodes.size(); ++index)
        links.push_back({nodes[index], nodes[(index + 1) % nodes.size()], LoopPolarity::Positive});
    timer.restart();
    scene.highlightCausalLinks(links);
    const int firstHighlightItems = scene.assistLayerItemCount();
    scene.highlightCausalLinks(links);
    const int secondHighlightItems = scene.assistLayerItemCount();
    const qint64 highlightNs = timer.nsecsElapsed();

    timer.restart();
    scene.clearLinkHighlights();
    const qint64 clearNs = timer.nsecsElapsed();

    LayerPanel panel(&controller);
    timer.restart();
    int panelReorderOperations = 0;
    for (int round = 0; round < 100; ++round) {
        QVector<LayerId> order;
        for (const LayerData &layer : controller.document().view(kDefaultViewId).layers())
            order.push_back(layer.id);
        std::rotate(order.begin(), order.begin() + 1, order.end());
        if (controller.reorderLayers(order))
            ++panelReorderOperations;
    }
    const qint64 panelReorderNs = timer.nsecsElapsed();
    const auto *layerList = panel.findChild<QListWidget *>(QStringLiteral("layerList"));
    const int panelRows = layerList ? layerList->count() : 0;
    const int panelButtons = panel.findChildren<QToolButton *>().size();

    QTextStream(stdout) << "operation,operations,total_ms,self_us_per_operation,elements,layers,analysis_items\n";
    report("layer_visibility", visibilityOperations, visibilityNs, nodes.size() + connectors.size(), layers.size(), 0);
    report("layer_reorder", reorderOperations, reorderNs, nodes.size() + connectors.size(), layers.size(), 0);
    report("real_selection", 1, selectionNs, selected, layers.size(), 0);
    report("assist_replace_twice", 2, highlightNs, nodes.size() + connectors.size(), layers.size(), secondHighlightItems);
    report("assist_clear", 1, clearNs, nodes.size() + connectors.size(), layers.size(), 0);
    report("panel_reorder_notifications", panelReorderOperations, panelReorderNs,
        nodes.size() + connectors.size(), layers.size(), panelRows);
    QTextStream(stdout) << "counts,document_resets=" << documentResets
                        << ",scene_layers=" << scene.sceneLayerCount()
                        << ",first_highlight_items=" << firstHighlightItems
                        << ",second_highlight_items=" << secondHighlightItems
                        << ",selected=" << selected
                        << ",panel_rows=" << panelRows << ",panel_buttons=" << panelButtons << '\n';

    const bool valid = visibilityOperations == 200 && reorderOperations == 100 && selected == 1000
        && firstHighlightItems == 1000 && secondHighlightItems == 1000 && scene.assistLayerItemCount() == 0
        && scene.sceneLayerCount() == 100 && documentResets == 0
        && panelReorderOperations == 100 && panelRows == 100 && panelButtons == 205
        && controller.simulationRevision() == simulationRevision
        && controller.compilationRevision() == compilationRevision;
    return valid ? 0 : 3;
}
