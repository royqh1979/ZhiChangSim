#include "DiagramScene.h"
#include "AppSettings.h"
#include "DocumentController.h"
#include "EditingSettingsPage.h"
#include "LayerPanel.h"
#include "MainWindow.h"

#include <QtTest>
#include <QAction>
#include <QCheckBox>
#include <QComboBox>
#include <QMessageBox>
#include <QPushButton>
#include <QSettings>
#include <QTimer>
#include <QListWidget>
#include <QLabel>
#include <QLayout>
#include <QToolButton>

using namespace qds::core;

class TestLayers : public QObject
{
    Q_OBJECT

private slots:
    void initTestCase();
    void cleanupTestCase();
    void controllerLayerCommands();
    void projectionCommandsAndAssociation();
    void sceneLayersAndAssist();
    void automaticConnectorProjection();
    void lockedCascadeAndPanelLifecycle();
    void compactPanelDragOrdering();
    void deletePreferencesAndDialog();
    void editingSettingsAndModelCut();
};

void TestLayers::initTestCase()
{
    QCoreApplication::setOrganizationName(QStringLiteral("ZhiChangSimTests"));
    QCoreApplication::setApplicationName(QStringLiteral("Layers"));
    QSettings().clear();
}

void TestLayers::cleanupTestCase()
{
    QSettings().clear();
}

void TestLayers::controllerLayerCommands()
{
    DocumentController controller;
    const EntityId stock = controller.createVariable(ElementKind::Stock, {10.0, 20.0});
    const LayerId inputs = controller.createLayer(QStringLiteral("Inputs"));
    QVERIFY(stock != 0 && inputs > kDefaultLayerId);
    QCOMPARE(controller.activeLayerId(), kDefaultLayerId);

    controller.setElementsLayer({stock}, inputs);
    QCOMPARE(controller.document().view(kDefaultViewId).layerId(stock), inputs);
    controller.undoStack().undo();
    QCOMPARE(controller.document().view(kDefaultViewId).layerId(stock), kDefaultLayerId);
    controller.undoStack().redo();
    QCOMPARE(controller.document().view(kDefaultViewId).layerId(stock), inputs);

    controller.setLayerState(inputs, false, false, true);
    const LayerData *layer = controller.document().view(kDefaultViewId).findLayer(inputs);
    QVERIFY(layer && !layer->visible && !layer->selectable && layer->locked);
    controller.undoStack().undo();
    layer = controller.document().view(kDefaultViewId).findLayer(inputs);
    QVERIFY(layer && layer->visible && layer->selectable && !layer->locked);

    controller.moveLayer(inputs, 1);
    QCOMPARE(controller.document().view(kDefaultViewId).layers().back().id, inputs);
    controller.undoStack().undo();
    QCOMPARE(controller.document().view(kDefaultViewId).layers().front().id, inputs);

    QVERIFY(controller.setActiveLayerId(inputs));
    const EntityId auxiliary = controller.createVariable(ElementKind::Variable, {50.0, 20.0});
    QCOMPARE(controller.document().view(kDefaultViewId).layerId(auxiliary), inputs);
    controller.setLayerState(inputs, false, true, false);
    QVERIFY(!controller.canCreateInActiveLayer());
    QCOMPARE(controller.createVariable(ElementKind::Variable, {80.0, 20.0}), EntityId(0));
    controller.setLayerState(inputs, true, true, true);
    QVERIFY(!controller.canCreateInActiveLayer());
    controller.setLayerState(inputs, true, true, false);
    QVERIFY(controller.canCreateInActiveLayer());

    QVERIFY(controller.deleteLayer(inputs, LayerDeletionMode::MoveToDefault));
    QVERIFY(!controller.document().view(kDefaultViewId).findLayer(inputs));
    QCOMPARE(controller.document().view(kDefaultViewId).layerId(stock), kDefaultLayerId);
    QCOMPARE(controller.document().view(kDefaultViewId).layerId(auxiliary), kDefaultLayerId);
    QCOMPARE(controller.activeLayerId(), kDefaultLayerId);
    controller.undoStack().undo();
    QVERIFY(controller.document().view(kDefaultViewId).findLayer(inputs));
    QCOMPARE(controller.document().view(kDefaultViewId).layerId(stock), inputs);
    QCOMPARE(controller.document().view(kDefaultViewId).layerId(auxiliary), inputs);
    controller.undoStack().redo();
    QVERIFY(!controller.document().view(kDefaultViewId).findLayer(inputs));

    QVERIFY(controller.setActiveLayerId(inputs) == false);
    controller.undoStack().undo();
    QVERIFY(controller.deleteLayer(inputs, LayerDeletionMode::RemoveProjections));
    QVERIFY(controller.document().find(stock));
    QVERIFY(!controller.document().view(kDefaultViewId).isProjected(stock));
    QVERIFY(!controller.document().view(kDefaultViewId).findLayer(inputs));
    controller.undoStack().undo();
    QVERIFY(controller.document().view(kDefaultViewId).isProjected(stock));
    QCOMPARE(controller.document().view(kDefaultViewId).layerId(stock), inputs);
    QVERIFY(controller.document().view(kDefaultViewId).findLayer(inputs));
}

void TestLayers::projectionCommandsAndAssociation()
{
    DocumentController controller;
    const EntityId stock = controller.createVariable(ElementKind::Stock, {0.0, 0.0});
    const EntityId cloud = controller.createCloud({200.0, 0.0});
    const EntityId flow = controller.createFlow(stock, cloud);
    const EntityId auxiliary = controller.createVariable(ElementKind::Variable, {0.0, 100.0});
    const EntityId connector = controller.createConnector(auxiliary, stock, ConnectorPolarity::Positive);
    QVERIFY(flow != 0 && connector != 0);
    QVERIFY(controller.setConnectorAnnotations(connector, ConnectorPolarity::Positive, true));

    QCOMPARE(controller.createConnector(auxiliary, stock, ConnectorPolarity::Negative), connector);
    const auto *definition = dynamic_cast<const Connector *>(controller.document().find(connector));
    QVERIFY(definition && definition->polarity() == ConnectorPolarity::Negative && definition->hasDelayMark());
    controller.undoStack().undo();
    definition = dynamic_cast<const Connector *>(controller.document().find(connector));
    QVERIFY(definition && definition->polarity() == ConnectorPolarity::Positive && definition->hasDelayMark());

    controller.removeProjections({stock});
    QVERIFY(controller.document().find(stock));
    QVERIFY(!controller.document().view(kDefaultViewId).isProjected(stock));
    QVERIFY(!controller.document().view(kDefaultViewId).isProjected(flow));
    QVERIFY(!controller.document().find(connector));
    QVERIFY(controller.document().view(kDefaultViewId).isProjected(auxiliary));
    controller.undoStack().undo();
    QVERIFY(controller.document().view(kDefaultViewId).isProjected(stock));
    QVERIFY(controller.document().view(kDefaultViewId).isProjected(flow));
    QVERIFY(controller.document().view(kDefaultViewId).isProjected(connector));
    controller.undoStack().redo();
    QVERIFY(!controller.document().view(kDefaultViewId).isProjected(stock));

    QVERIFY(controller.addProjection(stock, {20.0, 30.0}));
    QVERIFY(controller.addProjection(flow, {100.0, 30.0}));
    QVERIFY(controller.document().view(kDefaultViewId).isProjected(cloud));
    controller.removeProjections({auxiliary});
    const EntityId placeholder = controller.createVariable(ElementKind::Variable, {400.0, 300.0});
    const auto *existing = dynamic_cast<const ModelElement *>(controller.document().find(auxiliary));
    QVERIFY(existing);
    QVERIFY(controller.canAssociateNewElement(placeholder, existing->displayName()));
    QVERIFY(!controller.renameElement(placeholder, existing->displayName()));
    QVERIFY(controller.associateNewElement(placeholder, existing->displayName()));
    QVERIFY(!controller.document().find(placeholder));
    QVERIFY(controller.document().view(kDefaultViewId).isProjected(auxiliary));
    QCOMPARE(controller.document().view(kDefaultViewId).position(auxiliary), Vec2({400.0, 300.0}));
    controller.undoStack().undo();
    QVERIFY(controller.document().find(placeholder));
    QVERIFY(!controller.document().view(kDefaultViewId).isProjected(auxiliary));

    controller.undoStack().redo();
    controller.removeElements({stock});
    QVERIFY(!controller.document().find(stock));
    QVERIFY(!controller.document().find(flow));
}

void TestLayers::sceneLayersAndAssist()
{
    DocumentController controller;
    DiagramScene scene(&controller);
    const EntityId first = controller.createVariable(ElementKind::Variable, {0.0, 0.0});
    const EntityId second = controller.createVariable(ElementKind::Variable, {200.0, 0.0});
    const EntityId connector = controller.createConnector(first, second);
    QCOMPARE(scene.sceneLayerCount(), 1);
    const LayerId overlay = controller.createLayer(QStringLiteral("Overlay"));
    controller.setElementsLayer({first}, overlay);
    QCOMPARE(scene.sceneLayerCount(), 2);
    QVERIFY(scene.item(first)->parentItem() != scene.item(second)->parentItem());

    controller.setLayerState(overlay, false, true, false);
    QVERIFY(!scene.item(first)->isVisible());
    QVERIFY(!scene.item(connector)->isVisible());
    const QVector<LoopLink> links {{first, second, LoopPolarity::Positive}};
    QVERIFY(scene.highlightCausalLinks(links).contains(QStringLiteral("Highlighting")));
    QVERIFY(scene.assistLayerItemCount() > 0);
    QCOMPARE(scene.sceneLayerCount(), 2);
    const QImage exported = scene.renderImage();
    QVERIFY(!exported.isNull());
    QVERIFY(scene.linkHighlightCount() > 0);
    scene.clearLinkHighlights();
    QCOMPARE(scene.assistLayerItemCount(), 0);
    QCOMPARE(scene.sceneLayerCount(), 2);

    controller.setLayerState(overlay, true, false, false);
    scene.item(first)->setSelected(true);
    QVERIFY(!scene.item(first)->isSelected());
    QVERIFY(!scene.canSelectLoopLink(links.front()));
    controller.setLayerState(overlay, true, true, true);
    QVERIFY(!controller.canEditFromCanvas(first));
    controller.setLayerState(overlay, true, true, false);
    QVERIFY(controller.deleteLayer(overlay, LayerDeletionMode::MoveToDefault));
    QCOMPARE(scene.sceneLayerCount(), 1);
    QCOMPARE(scene.item(first)->parentItem(), scene.item(second)->parentItem());
}

void TestLayers::automaticConnectorProjection()
{
    Document document;
    const EntityId first = document.createVariable(kDefaultViewId, ElementKind::Variable, {0.0, 0.0});
    const EntityId second = document.createVariable(kDefaultViewId, ElementKind::Variable, {200.0, 0.0});
    ElementSnapshot connector;
    connector.kind = ElementKind::Connector;
    connector.from = first;
    connector.to = second;
    connector.polarity = ConnectorPolarity::Positive;
    connector.delayMark = true;
    QVERIFY(document.restore(connector));
    const EntityId connectorId = document.findConnector(first, second);
    QVERIFY(connectorId != 0 && !document.view(kDefaultViewId).isProjected(connectorId));

    DocumentController controller;
    controller.replaceDocument(std::move(document));
    controller.removeProjections({second});
    QVERIFY(controller.document().find(connectorId));
    QVERIFY(!controller.document().view(kDefaultViewId).isProjected(connectorId));
    QVERIFY(controller.addProjection(second, {300.0, 100.0}));
    QVERIFY(controller.document().view(kDefaultViewId).isProjected(connectorId));
    const auto *definition = dynamic_cast<const Connector *>(controller.document().find(connectorId));
    QVERIFY(definition && definition->polarity() == ConnectorPolarity::Positive && definition->hasDelayMark());
    QCOMPARE(controller.document().view(kDefaultViewId).layerId(connectorId), kDefaultLayerId);
    controller.undoStack().undo();
    QVERIFY(!controller.document().view(kDefaultViewId).isProjected(second));
    QVERIFY(controller.document().find(connectorId));
    QVERIFY(!controller.document().view(kDefaultViewId).isProjected(connectorId));
}

void TestLayers::lockedCascadeAndPanelLifecycle()
{
    DocumentController controller;
    const EntityId first = controller.createVariable(ElementKind::Variable, {0.0, 0.0});
    const EntityId second = controller.createVariable(ElementKind::Variable, {200.0, 0.0});
    const EntityId connector = controller.createConnector(first, second);
    const LayerId firstLayer = controller.createLayer(QStringLiteral("First"));
    const LayerId lockedLinks = controller.createLayer(QStringLiteral("Locked Links"));
    controller.setElementsLayer({first}, firstLayer);
    controller.setElementsLayer({connector}, lockedLinks);
    controller.setLayerState(lockedLinks, true, true, true);
    controller.removeProjections({first});
    QVERIFY(controller.document().view(kDefaultViewId).isProjected(first));
    QVERIFY(controller.document().view(kDefaultViewId).isProjected(connector));
    QVERIFY(!controller.deleteLayer(firstLayer, LayerDeletionMode::RemoveProjections));
    QVERIFY(controller.document().view(kDefaultViewId).findLayer(firstLayer));

    LayerPanel panel(&controller);
    auto *list = panel.findChild<QListWidget *>(QStringLiteral("layerList"));
    QVERIFY(list);
    QCOMPARE(panel.layout()->contentsMargins(), QMargins(5, 5, 5, 5));
    QCOMPARE(panel.layout()->spacing(), 5);
    QListWidgetItem *item = nullptr;
    for (int index = 0; index < list->count(); ++index) {
        QWidget *widget = list->itemWidget(list->item(index));
        auto *name = widget->findChild<QLabel *>(QStringLiteral("layerNameLabel"));
        if (name && name->text() == QStringLiteral("Locked Links"))
            item = list->item(index);
    }
    QVERIFY(item);
    QWidget *row = list->itemWidget(item);
    auto *locked = row->findChild<QToolButton *>(QStringLiteral("layerLockedButton"));
    auto *visible = row->findChild<QToolButton *>(QStringLiteral("layerVisibleButton"));
    QVERIFY(locked && visible);
    QVERIFY(!row->findChild<QToolButton *>(QStringLiteral("layerSelectableButton")));
    QCOMPARE(row->layout()->itemAt(0)->widget(), visible);
    QCOMPARE(row->layout()->itemAt(1)->widget(), locked);
    QCOMPARE(row->layout()->itemAt(2)->widget(), row->findChild<QLabel *>(QStringLiteral("layerNameLabel")));
    QVERIFY(!locked->toolTip().isEmpty() && !visible->toolTip().isEmpty());
    const QIcon lockedIcon = locked->icon();
    locked->click();
    QVERIFY(!controller.document().view(kDefaultViewId).findLayer(lockedLinks)->locked);
    QVERIFY(locked->icon().cacheKey() != lockedIcon.cacheKey());
    QCOMPARE(list->count(), 3);
    const QIcon visibleIcon = visible->icon();
    visible->click();
    QVERIFY(!controller.document().view(kDefaultViewId).findLayer(lockedLinks)->visible);
    QVERIFY(visible->icon().cacheKey() != visibleIcon.cacheKey());
    visible->click();
    QCOMPARE(list->count(), 3);
    controller.setLayerState(lockedLinks, true, false, false);
    visible->click();
    QVERIFY(!controller.document().view(kDefaultViewId).findLayer(lockedLinks)->visible);
    QVERIFY(!controller.document().view(kDefaultViewId).findLayer(lockedLinks)->selectable);
    visible->click();
    QVERIFY(controller.document().view(kDefaultViewId).findLayer(lockedLinks)->visible);
    QVERIFY(!controller.document().view(kDefaultViewId).findLayer(lockedLinks)->selectable);
    locked->click();
    QVERIFY(controller.document().view(kDefaultViewId).findLayer(lockedLinks)->locked);
    QVERIFY(!controller.document().view(kDefaultViewId).findLayer(lockedLinks)->selectable);
    locked->click();

    QVERIFY(controller.deleteLayer(firstLayer, LayerDeletionMode::RemoveProjections));
    QVERIFY(!controller.document().view(kDefaultViewId).isProjected(first));
    QVERIFY(!controller.document().find(connector));
    controller.undoStack().undo();
    QVERIFY(controller.document().view(kDefaultViewId).isProjected(first));
    controller.removeElements({first});
    QVERIFY(!controller.document().find(first));
}

void TestLayers::compactPanelDragOrdering()
{
    DocumentController controller;
    const LayerId first = controller.createLayer(QStringLiteral("First"));
    const LayerId second = controller.createLayer(QStringLiteral("Second"));
    LayerPanel panel(&controller);
    auto *list = panel.findChild<QListWidget *>(QStringLiteral("layerList"));
    QVERIFY(list);
    QCOMPARE(list->count(), 3);
    QCOMPARE(list->dragDropMode(), QAbstractItemView::InternalMove);
    QVERIFY(list->dragEnabled());
    QCOMPARE(controller.document().view(kDefaultViewId).layers()[0].id, second);
    QCOMPARE(controller.document().view(kDefaultViewId).layers()[1].id, first);

    QListWidgetItem *dragged = list->takeItem(0);
    list->insertItem(2, dragged);
    list->setCurrentRow(2);
    const int commands = controller.undoStack().count();
    QVERIFY(QMetaObject::invokeMethod(list->model(), "rowsMoved", Qt::DirectConnection,
        Q_ARG(QModelIndex, QModelIndex()), Q_ARG(int, 0), Q_ARG(int, 0),
        Q_ARG(QModelIndex, QModelIndex()), Q_ARG(int, 3)));
    QCOMPARE(controller.undoStack().count(), commands + 1);
    QCOMPARE(controller.document().view(kDefaultViewId).layers()[0].id, first);
    QCOMPARE(controller.document().view(kDefaultViewId).layers()[1].id, kDefaultLayerId);
    QCOMPARE(controller.document().view(kDefaultViewId).layers()[2].id, second);
    controller.undoStack().undo();
    QCOMPARE(controller.document().view(kDefaultViewId).layers()[0].id, second);
    QCOMPARE(controller.document().view(kDefaultViewId).layers()[1].id, first);
    QCOMPARE(controller.document().view(kDefaultViewId).layers()[2].id, kDefaultLayerId);
    controller.undoStack().redo();
    QCOMPARE(controller.document().view(kDefaultViewId).layers()[0].id, first);
    QCOMPARE(controller.document().view(kDefaultViewId).layers()[2].id, second);
    QVERIFY(!controller.reorderLayers({first, first, kDefaultLayerId}));
}

void TestLayers::deletePreferencesAndDialog()
{
    QSettings().clear();
    DocumentController controller;
    DiagramScene scene(&controller);
    const EntityId variable = controller.createVariable(ElementKind::Variable, {0.0, 0.0});
    scene.item(variable)->setSelected(true);
    QTimer::singleShot(0, &scene, [&scene]() {
        auto *dialog = qobject_cast<QMessageBox *>(QApplication::activeModalWidget());
        if (!dialog)
            return;
        auto *remember = dialog->findChild<QCheckBox *>(QStringLiteral("rememberDeleteChoice"));
        remember->setChecked(true);
        const auto buttons = dialog->findChildren<QPushButton *>();
        for (QPushButton *button : buttons) {
            if (button->text() == QStringLiteral("Remove from View"))
                button->click();
        }
    });
    scene.removeSelected();
    QVERIFY(controller.document().find(variable));
    QVERIFY(!controller.document().view(kDefaultViewId).isProjected(variable));
    QCOMPARE(loadCanvasDeleteAction(), CanvasDeleteAction::RemoveFromView);

    controller.addProjection(variable, {20.0, 30.0});
    scene.item(variable)->setSelected(true);
    scene.removeSelected();
    QVERIFY(controller.document().find(variable));
    QVERIFY(!controller.document().view(kDefaultViewId).isProjected(variable));

    saveCanvasDeleteAction(CanvasDeleteAction::Ask);
    controller.addProjection(variable, {40.0, 50.0});
    scene.item(variable)->setSelected(true);
    QTimer::singleShot(0, &scene, [&scene]() {
        auto *dialog = qobject_cast<QMessageBox *>(QApplication::activeModalWidget());
        if (!dialog)
            return;
        dialog->findChild<QCheckBox *>(QStringLiteral("rememberDeleteChoice"))->setChecked(true);
        const auto buttons = dialog->findChildren<QPushButton *>();
        for (QPushButton *button : buttons) {
            if (button->text() == QStringLiteral("Delete from Model"))
                button->click();
        }
    });
    scene.removeSelected();
    QVERIFY(!controller.document().find(variable));
    QCOMPARE(loadCanvasDeleteAction(), CanvasDeleteAction::DeleteFromModel);

    const EntityId second = controller.createVariable(ElementKind::Variable, {100.0, 0.0});
    scene.item(second)->setSelected(true);
    scene.removeSelected();
    QVERIFY(!controller.document().find(second));

    saveCanvasDeleteAction(CanvasDeleteAction::Ask);
    const EntityId third = controller.createVariable(ElementKind::Variable, {200.0, 0.0});
    scene.item(third)->setSelected(true);
    QTimer::singleShot(0, &scene, [&scene]() {
        auto *dialog = qobject_cast<QMessageBox *>(QApplication::activeModalWidget());
        if (!dialog)
            return;
        dialog->findChild<QCheckBox *>(QStringLiteral("rememberDeleteChoice"))->setChecked(true);
        dialog->button(QMessageBox::Cancel)->click();
    });
    scene.removeSelected();
    QVERIFY(controller.document().view(kDefaultViewId).isProjected(third));
    QCOMPARE(loadCanvasDeleteAction(), CanvasDeleteAction::Ask);
}

void TestLayers::editingSettingsAndModelCut()
{
    QSettings().clear();
    EditingSettingsPage page;
    page.load();
    auto *choice = page.findChild<QComboBox *>(QStringLiteral("canvasDeleteAction"));
    QVERIFY(choice);
    choice->setCurrentIndex(choice->findData(QStringLiteral("remove-from-view")));
    QVERIFY(page.apply());
    QCOMPARE(loadCanvasDeleteAction(), CanvasDeleteAction::RemoveFromView);
    choice->setCurrentIndex(choice->findData(QStringLiteral("delete-from-model")));
    QVERIFY(page.apply());
    QCOMPARE(loadCanvasDeleteAction(), CanvasDeleteAction::DeleteFromModel);
    QSettings().setValue(QStringLiteral("editing/canvasDeleteAction"), QStringLiteral("invalid"));
    QCOMPARE(loadCanvasDeleteAction(), CanvasDeleteAction::Ask);

    MainWindow window;
    auto *scene = window.findChild<DiagramScene *>();
    auto *controller = window.findChild<DocumentController *>();
    auto *cut = window.findChild<QAction *>(QStringLiteral("cutAction"));
    auto *paste = window.findChild<QAction *>(QStringLiteral("pasteAction"));
    QVERIFY(scene && controller && cut && paste);
    const EntityId stock = controller->createVariable(ElementKind::Stock, {0.0, 0.0});
    const EntityId auxiliary = controller->createVariable(ElementKind::Variable, {200.0, 0.0});
    const EntityId connector = controller->createConnector(stock, auxiliary);
    for (EntityId id : {stock, auxiliary, connector})
        scene->item(id)->setSelected(true);
    QTimer::singleShot(0, &window, [&window]() {
        auto *dialog = qobject_cast<QMessageBox *>(QApplication::activeModalWidget());
        if (dialog) {
            QVERIFY(dialog->text().contains(QStringLiteral("deletes the selected elements from the model")));
            QVERIFY(!dialog->text().contains(QStringLiteral("every view")));
            dialog->button(QMessageBox::Yes)->click();
        }
    });
    cut->trigger();
    QVERIFY(!controller->document().find(stock));
    QVERIFY(!controller->document().find(auxiliary));
    QVERIFY(!controller->document().find(connector));
    paste->trigger();
    const ModelElement *newStock = controller->document().findByName(QStringLiteral("Stock1"));
    const ModelElement *newAuxiliary = controller->document().findByName(QStringLiteral("Variable1"));
    QVERIFY(newStock && newAuxiliary);
    QVERIFY(newStock->id() != stock && newAuxiliary->id() != auxiliary);
    QVERIFY(scene->item(newStock->id()) && scene->item(newAuxiliary->id()));
    QVERIFY(controller->document().findConnector(newStock->id(), newAuxiliary->id()) != 0);
}

QObject *createTestLayers()
{
    return new TestLayers;
}

#include "TestLayers.moc"
