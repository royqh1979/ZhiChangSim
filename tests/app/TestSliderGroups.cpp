#include "DocumentController.h"
#include "DiagramScene.h"
#include "DiagramView.h"
#include "MainWindow.h"
#include "ModelParameterChoice.h"
#include "ModelParameterControl.h"
#include "ModelParameterSlider.h"
#include "DefinitionEditorDialogs.h"
#include "EquationEditor.h"
#include "SimulationParametersPage.h"
#include "SliderGroupItem.h"
#include "SliderGroupSettingsDialog.h"
#include "SliderGroupWidget.h"

#include <QContextMenuEvent>
#include <QCheckBox>
#include <QComboBox>
#include <QDockWidget>
#include <QGraphicsProxyWidget>
#include <QGraphicsSceneContextMenuEvent>
#include <QLabel>
#include <QLayout>
#include <QLineEdit>
#include <QListWidget>
#include <QMenu>
#include <QMessageBox>
#include <QMouseEvent>
#include <QScrollArea>
#include <QSettings>
#include <QSlider>
#include <QTabWidget>
#include <QTemporaryDir>
#include <QTimer>
#include <QToolBar>
#include <QTreeWidget>
#include <QTreeWidgetItem>
#include <QtTest>

using namespace qds::core;

namespace {

EntityId createModelParameter(DocumentController &controller, const QString &name, const QString &value,
    const QPointF &position)
{
    const EntityId id = controller.createVariable(ElementKind::Variable, position);
    controller.renameElement(id, name);
    controller.setEquation(id, value);
    if (!controller.setModelParameter(id, true))
        return 0;
    return id;
}

EntityId createLookupParameter(DocumentController &controller, const QString &name, const QPointF &position,
    bool duplicateNames = false)
{
    const EntityId id = controller.createLookup(position);
    controller.renameElement(id, name);
    const auto base = LookupDefinition::create({0.0, 1.0}, {1.0, 1.0}, LookupKind::Continuous);
    const auto high = LookupDefinition::create({0.0, 1.0}, {3.0, 3.0}, LookupKind::Continuous);
    if (!base || !high)
        return 0;
    const auto alternatives = LookupAlternatives::create({
        LookupAlternative(QStringLiteral("base"), QStringLiteral("Base"), *base),
        LookupAlternative(QStringLiteral("high"), duplicateNames ? QStringLiteral("Base") : QStringLiteral("High"), *high)},
        QStringLiteral("base"));
    if (!alternatives || !controller.setLookupAlternatives(id, *alternatives)
        || !controller.setModelParameter(id, true))
        return 0;
    return id;
}

ModelParameterChoice *elementParameterChoice(DiagramScene *scene)
{
    for (QGraphicsItem *item : scene->items()) {
        auto *proxy = qgraphicsitem_cast<QGraphicsProxyWidget *>(item);
        if (proxy && proxy->widget())
            if (auto *choice = qobject_cast<ModelParameterChoice *>(proxy->widget()))
                return choice;
    }
    return nullptr;
}

ModelParameterSlider *elementParameterSlider(DiagramScene *scene)
{
    for (QGraphicsItem *item : scene->items()) {
        auto *proxy = qgraphicsitem_cast<QGraphicsProxyWidget *>(item);
        if (proxy && proxy->widget() && proxy->widget()->objectName() == QStringLiteral("modelParameterSliderWidget"))
            return qobject_cast<ModelParameterSlider *>(proxy->widget());
    }
    return nullptr;
}

QList<SliderGroupItem *> sliderItems(DiagramScene *scene)
{
    QList<SliderGroupItem *> result;
    for (QGraphicsItem *graphics : scene->items()) {
        if (auto *item = qobject_cast<SliderGroupItem *>(graphics->toGraphicsObject())) {
            if (item->objectName() != QStringLiteral("creationPreview"))
                result.push_back(item);
        }
    }
    std::sort(result.begin(), result.end(), [](const SliderGroupItem *left, const SliderGroupItem *right) {
        return left->id() < right->id();
    });
    return result;
}

}

class TestSliderGroups : public QObject
{
    Q_OBJECT

private slots:
    void controllerLifecycle();
    void panelLayoutAndSynchronization();
    void settingsAndLock();
    void creationAndPersistence();
    void modelParameterTypesAndInvalidation();
    void lookupParameterControls();
    void lookupCreationSettingsAndPersistence();
    void lookupControlLifetime();
};

void TestSliderGroups::controllerLifecycle()
{
    DocumentController controller;
    const EntityId rate = createModelParameter(controller, QStringLiteral("rate"), QStringLiteral("2"), QPointF());
    const EntityId coverage = createModelParameter(controller, QStringLiteral("coverage"), QStringLiteral("3"), QPointF(100.0, 0.0));
    SliderGroupDefinition::Data data;
    data.parameterIds = {rate, coverage};
    const EntityId first = controller.createSliderGroup(data, QPointF(300.0, 200.0));
    const EntityId second = controller.createSliderGroup(data, QPointF(650.0, 200.0));
    QVERIFY(first != 0 && second != 0 && first != second);

    SliderGroupDefinition::Data updated = data;
    updated.parameterIds = {coverage};
    updated.width = 420.0;
    updated.height = 220.0;
    QVERIFY(controller.setSliderGroup(first, updated));
    QCOMPARE(static_cast<const SliderGroupDefinition *>(controller.document().find(first))->data(), updated);
    controller.undoStack().undo();
    QCOMPARE(static_cast<const SliderGroupDefinition *>(controller.document().find(first))->data(), data);
    controller.undoStack().redo();
    QCOMPARE(static_cast<const SliderGroupDefinition *>(controller.document().find(first))->data(), updated);

    const ViewId copy = controller.duplicateView(kDefaultViewId);
    QVERIFY(copy != 0);
    int copiedGroups = 0;
    int updatedGroups = 0;
    for (const DocumentElement *element : controller.document().view(copy).projectedElements()) {
        if (element->kind() != ElementKind::SliderGroup)
            continue;
        ++copiedGroups;
        const auto *group = static_cast<const SliderGroupDefinition *>(element);
        if (group->data() == updated)
            ++updatedGroups;
        else
            QCOMPARE(group->data(), data);
    }
    QCOMPARE(copiedGroups, 2);
    QCOMPARE(updatedGroups, 1);
    QVERIFY(controller.setActiveViewId(kDefaultViewId));

    const LayerId overlay = controller.createLayer(QStringLiteral("Overlay"));
    QVERIFY(overlay != 0);
    const EntityId layerCopy = controller.copySliderGroupToLayer(second, overlay);
    QVERIFY(layerCopy != 0 && layerCopy != second);
    QCOMPARE(controller.document().view(kDefaultViewId).layerId(layerCopy), overlay);
    controller.undoStack().undo();
    QVERIFY(!controller.document().find(layerCopy));

    QVERIFY(controller.addElementsToView(copy, {second}));

    const auto clipboard = controller.copyElements({rate, coverage, second});
    const QVector<EntityId> pasted = controller.pasteClipboard(clipboard, QPointF(30.0, 40.0));
    QCOMPARE(pasted.size(), 3);
    const SliderGroupDefinition *pastedGroup = nullptr;
    for (EntityId id : pasted) {
        if (controller.document().find(id)->kind() == ElementKind::SliderGroup)
            pastedGroup = static_cast<const SliderGroupDefinition *>(controller.document().find(id));
    }
    QVERIFY(pastedGroup);
    QCOMPARE(pastedGroup->data().parameterIds.size(), 2);
    QVERIFY(!pastedGroup->data().parameterIds.contains(rate));
    QVERIFY(!pastedGroup->data().parameterIds.contains(coverage));
    for (EntityId literal : pastedGroup->data().parameterIds)
        QVERIFY(controller.document().isScalarLiteralVariable(literal));

    controller.removeElements({rate});
    for (const ViewDefinition *view : controller.document().views()) {
        for (const DocumentElement *element : view->projectedElements()) {
            if (element->kind() != ElementKind::SliderGroup)
                continue;
            const auto *group = static_cast<const SliderGroupDefinition *>(element);
            QVERIFY(!group->data().parameterIds.contains(rate));
        }
    }
    QVERIFY(static_cast<const SliderGroupDefinition *>(controller.document().find(first))->data().parameterIds.contains(coverage));
    QVERIFY(static_cast<const SliderGroupDefinition *>(controller.document().find(second))->data().parameterIds.contains(coverage));
    controller.undoStack().undo();
    QVERIFY(controller.document().find(rate));
    QCOMPARE(static_cast<const SliderGroupDefinition *>(controller.document().find(second))->data(), data);
    controller.undoStack().redo();
    QVERIFY(!controller.document().find(rate));
    QVERIFY(!static_cast<const SliderGroupDefinition *>(controller.document().find(second))->data().parameterIds.contains(rate));
}

void TestSliderGroups::panelLayoutAndSynchronization()
{
    MainWindow window;
    window.show();
    QVERIFY(QTest::qWaitForWindowExposed(&window));
    auto *controller = window.findChild<DocumentController *>();
    auto *scene = window.findChild<DiagramScene *>();
    const EntityId rate = createModelParameter(*controller, QStringLiteral("rate"), QStringLiteral("2"), QPointF());
    const EntityId coverage = createModelParameter(*controller, QStringLiteral("coverage"), QStringLiteral("3"), QPointF(100.0, 0.0));
    SliderGroupDefinition::Data data;
    data.parameterIds = {rate, coverage};
    const EntityId first = controller->createSliderGroup(data, QPointF(300.0, 200.0));
    const EntityId second = controller->createSliderGroup(data, QPointF(700.0, 200.0));
    QVERIFY(first != 0 && second != 0);
    const QList<SliderGroupItem *> items = sliderItems(scene);
    QCOMPARE(items.size(), 2);
    QGraphicsProxyWidget *proxy = nullptr;
    for (QGraphicsItem *child : items[0]->childItems()) {
        if (auto *candidate = qgraphicsitem_cast<QGraphicsProxyWidget *>(child))
            proxy = candidate;
    }
    QVERIFY(proxy);
    QCOMPARE(proxy->pos().x(), -data.width / 2.0 + 4.0);
    QCOMPARE(proxy->pos().y(), -data.height / 2.0 + 4.0);
    QCOMPARE(proxy->size().width(), data.width - 8.0);
    QCOMPARE(proxy->size().height(), data.height - 8.0);
    QVERIFY(items[0]->labelRect().isEmpty());
    const QMargins margins = items[0]->widget()->layout()->contentsMargins();
    QCOMPARE(margins, QMargins(4, 4, 4, 4));
    QCOMPARE(items[0]->widget()->layout()->spacing(), 2);
    QVERIFY(items[0]->widget()->findChildren<QScrollArea *>().isEmpty());
    QCOMPARE(items[0]->widget()->rowCount(), 2);
    QCOMPARE(items[1]->widget()->rowCount(), 2);

    auto *firstSlider = qobject_cast<ModelParameterSlider *>(items[0]->widget()->controlAt(0));
    auto *otherSlider = qobject_cast<ModelParameterSlider *>(items[1]->widget()->controlAt(0));
    QSlider *input = firstSlider->findChild<QSlider *>(QStringLiteral("modelParameterSlider"));
    QSlider *otherInput = otherSlider->findChild<QSlider *>(QStringLiteral("modelParameterSlider"));
    QVERIFY(input && otherInput);
    QLabel *name = firstSlider->findChild<QLabel *>(QStringLiteral("modelParameterName"));
    QVERIFY(name);
    QCOMPARE(input->cursor().shape(), Qt::SizeHorCursor);
    QCOMPARE(name->cursor().shape(), Qt::OpenHandCursor);
    QCOMPARE(firstSlider->layout()->count(), 2);
    QVERIFY(firstSlider->findChild<QLabel *>(QStringLiteral("modelParameterCompactValue"))->isVisible());
    QVERIFY(!firstSlider->findChild<QLabel *>(QStringLiteral("modelParameterMinimum"))->isVisible());
    QVERIFY(!firstSlider->findChild<QLabel *>(QStringLiteral("modelParameterMaximum"))->isVisible());
    const quint64 planRevision = controller->planRevision();
    input->setValue(input->maximum());
    QCOMPARE(static_cast<const ModelElement *>(controller->document().find(rate))->equation(), QStringLiteral("4"));
    QCOMPARE(input->value(), otherInput->value());
    QCOMPARE(otherSlider->findChild<QLabel *>(QStringLiteral("modelParameterCompactValue"))->text(), QStringLiteral("4"));
    QCOMPARE(controller->planRevision(), planRevision);

    const QPointF originalPosition = items[0]->pos();
    const int commands = controller->undoStack().count();
    const QPoint center = name->rect().center();
    QMouseEvent press(QEvent::MouseButtonPress, center, name->mapToGlobal(center), Qt::LeftButton,
        Qt::LeftButton, Qt::NoModifier);
    QApplication::sendEvent(name, &press);
    const QPoint target = center + QPoint(30, 20);
    QMouseEvent move(QEvent::MouseMove, target, name->mapToGlobal(target), Qt::NoButton,
        Qt::LeftButton, Qt::NoModifier);
    QApplication::sendEvent(name, &move);
    QMouseEvent release(QEvent::MouseButtonRelease, target, name->mapToGlobal(target), Qt::LeftButton,
        Qt::NoButton, Qt::NoModifier);
    QApplication::sendEvent(name, &release);
    const QPointF expectedPosition = scene->snapPoint(originalPosition + QPointF(30.0, 20.0));
    QCOMPARE(items[0]->pos(), expectedPosition);
    QCOMPARE(controller->document().view(kDefaultViewId).position(first), Vec2({expectedPosition.x(), expectedPosition.y()}));
    QCOMPARE(controller->undoStack().count(), commands + 1);
}

void TestSliderGroups::settingsAndLock()
{
    MainWindow window;
    window.show();
    QVERIFY(QTest::qWaitForWindowExposed(&window));
    auto *controller = window.findChild<DocumentController *>();
    auto *scene = window.findChild<DiagramScene *>();
    const EntityId rate = createModelParameter(*controller, QStringLiteral("rate"), QStringLiteral("2"), QPointF());
    const EntityId coverage = createModelParameter(*controller, QStringLiteral("coverage"), QStringLiteral("3"), QPointF(100.0, 0.0));
    SliderGroupDefinition::Data data;
    data.parameterIds = {rate, coverage};
    const EntityId id = controller->createSliderGroup(data, QPointF(300.0, 200.0));
    SliderGroupItem *item = sliderItems(scene).front();
    QTimer::singleShot(50, &window, [&window, coverage]() {
        auto *menu = qobject_cast<QMenu *>(QApplication::activePopupWidget());
        QVERIFY(menu);
        QAction *settings = menu->findChild<QAction *>(QStringLiteral("sliderGroupSettingsAction"));
        QAction *formula = menu->findChild<QAction *>(QStringLiteral("formulaEditorAction"));
        QAction *display = menu->findChild<QAction *>(QStringLiteral("displayPropertiesAction"));
        QMenu *copyLayer = menu->findChild<QMenu *>(QStringLiteral("copyToLayerMenu"));
        QVERIFY(settings && settings->isEnabled());
        QVERIFY(!formula);
        QVERIFY(display);
        QVERIFY(copyLayer);
        QTimer::singleShot(50, &window, [coverage]() {
            auto *dialog = qobject_cast<SliderGroupSettingsDialog *>(QApplication::activeModalWidget());
            QVERIFY(dialog);
            auto *variables = dialog->findChild<QListWidget *>(QStringLiteral("sliderGroupParameterList"));
            QVERIFY(variables && variables->count() == 2);
            for (int row = 0; row < variables->count(); ++row) {
                QListWidgetItem *entry = variables->item(row);
                entry->setCheckState(entry->data(Qt::UserRole).toULongLong() == coverage ? Qt::Checked : Qt::Unchecked);
            }
            dialog->accept();
        });
        settings->trigger();
        menu->close();
    });
    QGraphicsSceneContextMenuEvent context(QEvent::GraphicsSceneContextMenu);
    context.setScenePos(item->scenePos());
    context.setScreenPos(QPoint(100, 100));
    QApplication::sendEvent(scene, &context);
    QTRY_COMPARE(item->widget()->rowCount(), 1);
    QCOMPARE(item->widget()->controlAt(0)->parameterId(), coverage);
    QCOMPARE(static_cast<const SliderGroupDefinition *>(controller->document().find(id))->data().parameterIds,
        (QVector<EntityId> {coverage}));

    QSlider *slider = item->widget()->controlAt(0)->findChild<QSlider *>(QStringLiteral("modelParameterSlider"));
    QAction *lockAction = window.findChild<QAction *>(QStringLiteral("lockAction"));
    lockAction->trigger();
    QVERIFY(scene->editingLocked());
    QVERIFY(slider->isEnabled());
    const QPointF lockedPosition = item->pos();
    QLabel *name = item->widget()->controlAt(0)->findChild<QLabel *>(QStringLiteral("modelParameterName"));
    const QPoint center = name->rect().center();
    QMouseEvent press(QEvent::MouseButtonPress, center, name->mapToGlobal(center), Qt::LeftButton,
        Qt::LeftButton, Qt::NoModifier);
    QApplication::sendEvent(name, &press);
    const QPoint target = center + QPoint(30, 20);
    QMouseEvent move(QEvent::MouseMove, target, name->mapToGlobal(target), Qt::NoButton,
        Qt::LeftButton, Qt::NoModifier);
    QApplication::sendEvent(name, &move);
    QMouseEvent release(QEvent::MouseButtonRelease, target, name->mapToGlobal(target), Qt::LeftButton,
        Qt::NoButton, Qt::NoModifier);
    QApplication::sendEvent(name, &release);
    QCOMPARE(item->pos(), lockedPosition);
    bool settingsDisabled = false;
    QTimer::singleShot(50, &window, [&settingsDisabled]() {
        auto *menu = qobject_cast<QMenu *>(QApplication::activePopupWidget());
        if (!menu)
            return;
        QAction *settings = menu->findChild<QAction *>(QStringLiteral("sliderGroupSettingsAction"));
        settingsDisabled = settings && !settings->isEnabled();
        menu->close();
    });
    QApplication::sendEvent(scene, &context);
    QTRY_VERIFY(settingsDisabled);
    lockAction->trigger();
    QVERIFY(controller->setLayerState(controller->document().view(kDefaultViewId).defaultLayerId(),
        true, false, true));
    QVERIFY(!slider->isEnabled());
}

void TestSliderGroups::creationAndPersistence()
{
    MainWindow window;
    window.show();
    QVERIFY(QTest::qWaitForWindowExposed(&window));
    auto *controller = window.findChild<DocumentController *>();
    auto *scene = window.findChild<DiagramScene *>();
    auto *view = window.findChild<DiagramView *>();
    createModelParameter(*controller, QStringLiteral("rate"), QStringLiteral("2"), QPointF());
    createModelParameter(*controller, QStringLiteral("coverage"), QStringLiteral("3"), QPointF(100.0, 0.0));
    QAction *create = window.findChild<QAction *>(QStringLiteral("sliderGroupAction"));
    auto *chart = window.findChild<QAction *>(QStringLiteral("canvasChartAction"));
    auto *drawingToolBar = window.findChild<QToolBar *>(QStringLiteral("editToolBar"));
    auto *simulationToolBar = window.findChild<QToolBar *>(QStringLiteral("simulationToolBar"));
    QVERIFY(create && chart && drawingToolBar && simulationToolBar);
    QVERIFY(drawingToolBar->actions().contains(create));
    QVERIFY(!simulationToolBar->actions().contains(create));
    QCOMPARE(drawingToolBar->actions().indexOf(create), drawingToolBar->actions().indexOf(chart) + 1);
    create->trigger();
    QTest::mouseClick(view->viewport(), Qt::LeftButton, Qt::NoModifier,
        view->mapFromScene(QPointF(300.0, 300.0)));
    QCOMPARE(sliderItems(scene).size(), 1);
    QCOMPARE(sliderItems(scene).front()->widget()->rowCount(), 2);
    QTest::mouseClick(view->viewport(), Qt::LeftButton, Qt::NoModifier,
        view->mapFromScene(QPointF(800.0, 300.0)));
    QCOMPARE(sliderItems(scene).size(), 2);
    QVERIFY(!window.findChild<QDockWidget *>(QStringLiteral("constantsDock")));
    QCOMPARE(sliderItems(scene)[0]->widget()->rowCount(), 2);
    QCOMPARE(sliderItems(scene)[1]->widget()->rowCount(), 2);
    const QPoint cancelPoint = view->viewport()->rect().center();
    QMouseEvent cancelPress(QEvent::MouseButtonPress, cancelPoint, view->viewport()->mapToGlobal(cancelPoint),
        Qt::RightButton, Qt::RightButton, Qt::NoModifier);
    QApplication::sendEvent(view->viewport(), &cancelPress);
    QMouseEvent cancelRelease(QEvent::MouseButtonRelease, cancelPoint, view->viewport()->mapToGlobal(cancelPoint),
        Qt::RightButton, Qt::NoButton, Qt::NoModifier);
    QApplication::sendEvent(view->viewport(), &cancelRelease);
    QCOMPARE(scene->tool(), DiagramScene::Tool::Select);
    QVERIFY(window.findChild<QAction *>(QStringLiteral("selectAction"))->isChecked());
    QVERIFY(!create->isChecked());

    QSettings settings;
    const QString deletePreference = QStringLiteral("editing/canvasDeleteAction");
    const QVariant previousPreference = settings.value(deletePreference);
    settings.setValue(deletePreference, QStringLiteral("ask"));
    const EntityId removed = sliderItems(scene).front()->id();
    scene->clearSelection();
    scene->item(removed)->setSelected(true);
    bool deleteChoiceShown = false;
    QTimer promptTimer;
    promptTimer.setSingleShot(true);
    connect(&promptTimer, &QTimer::timeout, scene, [&]() {
        auto *dialog = qobject_cast<QMessageBox *>(QApplication::activeModalWidget());
        if (!dialog || dialog->objectName() != QStringLiteral("canvasDeleteDialog"))
            return;
        deleteChoiceShown = true;
        dialog->reject();
    });
    promptTimer.start(0);
    scene->removeSelected();
    promptTimer.stop();
    settings.setValue(deletePreference, previousPreference);
    QVERIFY(!deleteChoiceShown);
    QVERIFY(!controller->document().find(removed));
    QVERIFY(controller->document().findByName("rate"));
    QVERIFY(controller->document().findByName("coverage"));
    controller->undoStack().undo();
    QCOMPARE(sliderItems(scene).size(), 2);

    QTemporaryDir directory;
    QVERIFY(directory.isValid());
    const QString path = directory.filePath(QStringLiteral("sliders.qds"));
    QVERIFY(window.saveFile(path));
    MainWindow reopened;
    reopened.show();
    QVERIFY(QTest::qWaitForWindowExposed(&reopened));
    QVERIFY(reopened.openFile(path));
    auto *restoredScene = reopened.findChild<DiagramScene *>();
    const QList<SliderGroupItem *> restored = sliderItems(restoredScene);
    QCOMPARE(restored.size(), 2);
    QCOMPARE(restored[0]->widget()->rowCount(), 2);
    QCOMPARE(restored[1]->widget()->rowCount(), 2);
    QVERIFY(!reopened.findChild<QDockWidget *>(QStringLiteral("constantsDock")));
}

void TestSliderGroups::modelParameterTypesAndInvalidation()
{
    MainWindow window;
    window.show();
    QVERIFY(QTest::qWaitForWindowExposed(&window));
    auto *controller = window.findChild<DocumentController *>();
    auto *scene = window.findChild<DiagramScene *>();
    const EntityId stock = controller->createVariable(ElementKind::Stock, QPointF());
    controller->renameElement(stock, "Stock");
    controller->setInitialEquation(stock, "10");
    const EntityId cloud = controller->createCloud(QPointF(-200.0, 0.0));
    const EntityId flow = controller->createFlow(cloud, stock);
    controller->renameElement(flow, "Supply");
    controller->setEquation(flow, "2");
    const EntityId rate = createModelParameter(*controller, QStringLiteral("Rate"), QStringLiteral("1"), QPointF(0.0, 150.0));
    QVERIFY(!controller->document().isModelParameter(stock));
    QVERIFY(!controller->document().isModelParameter(flow));
    QVERIFY(controller->document().isModelParameter(rate));

    SettingsDialog settings;
    settings.addPage(new SimulationParametersPage(controller));
    auto *list = settings.findChild<QTreeWidget *>(QStringLiteral("modelParameterList"));
    QVERIFY(list);
    bool foundStock = false;
    for (int groupIndex = 0; groupIndex < list->topLevelItemCount(); ++groupIndex) {
        for (int index = 0; index < list->topLevelItem(groupIndex)->childCount(); ++index) {
            QTreeWidgetItem *item = list->topLevelItem(groupIndex)->child(index);
            if (item->data(0, Qt::UserRole).toULongLong() == static_cast<qulonglong>(stock)) {
                item->setCheckState(0, Qt::Checked);
                foundStock = true;
            }
        }
    }
    QVERIFY(foundStock);
    settings.findChild<QLineEdit *>(QStringLiteral("modelParameterFilter"))->setText(QStringLiteral("Stock"));
    for (int groupIndex = 0; groupIndex < list->topLevelItemCount(); ++groupIndex) {
        for (int index = 0; index < list->topLevelItem(groupIndex)->childCount(); ++index) {
            QTreeWidgetItem *item = list->topLevelItem(groupIndex)->child(index);
            QCOMPARE(!item->isHidden(), item->text(0) == QStringLiteral("Stock"));
        }
    }
    settings.findChild<QLineEdit *>(QStringLiteral("modelParameterFilter"))->clear();
    settings.accept();
    QVERIFY(controller->document().isModelParameter(stock));
    controller->undoStack().undo();
    QVERIFY(!controller->document().isModelParameter(stock));
    controller->undoStack().redo();
    QVERIFY(controller->document().isModelParameter(stock));
    QVERIFY(static_cast<const ModelElement *>(controller->document().find(stock))->parameterRange());

    ModelElementEditorDialog editor(controller, flow);
    auto *parameter = editor.findChild<QCheckBox *>(QStringLiteral("modelParameter"));
    QVERIFY(parameter);
    QVERIFY(!parameter->toolTip().isEmpty());
    QVERIFY(!editor.findChild<QCheckBox *>(QStringLiteral("interactiveElement")));
    auto *tabs = editor.findChild<QTabWidget *>(QStringLiteral("formulaTabs"));
    QVERIFY(tabs);
    QCOMPARE(tabs->tabText(2), QStringLiteral("Simulation range"));
    parameter->setChecked(true);
    editor.accept();
    QVERIFY(controller->document().isModelParameter(flow));
    QVERIFY(static_cast<const ModelElement *>(controller->document().find(flow))->parameterRange());
    ElementSnapshot invalidStock = *controller->document().capture(stock);
    invalidStock.initialEquation = QStringLiteral("1 + 2");
    QVERIFY(!controller->applyDefinition(invalidStock));
    QCOMPARE(static_cast<const Stock *>(controller->document().find(stock))->initialEquation(), QStringLiteral("10"));

    QAction *lock = window.findChild<QAction *>(QStringLiteral("lockAction"));
    lock->trigger();
    scene->item(stock)->setSelected(true);
    auto *elementSlider = elementParameterSlider(scene);
    QVERIFY(elementSlider && elementSlider->isVisible());
    QCOMPARE(elementSlider->parameterId(), stock);
    scene->clearSelection();
    scene->item(flow)->setSelected(true);
    QVERIFY(elementSlider->isVisible());
    QCOMPARE(elementSlider->parameterId(), flow);
    auto *flowItem = dynamic_cast<FlowItem *>(scene->item(flow));
    QVERIFY(flowItem);
    auto *proxy = dynamic_cast<QGraphicsProxyWidget *>(elementSlider->graphicsProxyWidget());
    QVERIFY(proxy);
    const QRectF anchor = flowItem->labelRect().united(flowItem->valueRect());
    QCOMPARE(proxy->pos().y(), flowItem->mapToScene(QPointF(anchor.center().x(), anchor.bottom())).y() + 4.0);

    SliderGroupDefinition::Data data;
    data.parameterIds = {stock, flow};
    const EntityId panel = controller->createSliderGroup(data, QPointF(400.0, 250.0));
    QVERIFY(panel != 0);
    SliderGroupItem *group = sliderItems(scene).front();
    QCOMPARE(group->widget()->rowCount(), 2);
    QSlider *stockSlider = group->widget()->controlAt(0)->findChild<QSlider *>(QStringLiteral("modelParameterSlider"));
    QVERIFY(stockSlider);
    stockSlider->setValue(stockSlider->maximum());
    QCOMPARE(static_cast<const Stock *>(controller->document().find(stock))->initialEquation(), QStringLiteral("20"));

    scene->clearSelection();
    scene->item(stock)->setSelected(true);
    QVERIFY(controller->setModelParameter(stock, false));
    QVERIFY(!elementSlider->isVisible());
    QVERIFY(!stockSlider->isEnabled());
    group->widget()->setReadOnly(true);
    group->widget()->setReadOnly(false);
    QVERIFY(!stockSlider->isEnabled());
    QCOMPARE(group->widget()->controlAt(0)->findChild<QLabel *>(QStringLiteral("modelParameterCompactValue"))->text(),
        QStringLiteral("—"));
    QVERIFY(controller->setModelParameter(stock, true));
    QVERIFY(stockSlider->isEnabled());
    scene->clearSelection();
    scene->item(stock)->setSelected(true);
    QVERIFY(elementSlider->isVisible());

    ModelElementEditorDialog exitEditor(controller, stock);
    exitEditor.findChild<QCheckBox *>(QStringLiteral("modelParameter"))->setChecked(false);
    exitEditor.findChild<EquationEditor *>(QStringLiteral("equationEdit"))->setText(QStringLiteral("1 + 2"));
    exitEditor.accept();
    QVERIFY(!controller->document().isModelParameter(stock));
    QVERIFY(!static_cast<const ModelElement *>(controller->document().find(stock))->parameterRange());
    QCOMPARE(static_cast<const Stock *>(controller->document().find(stock))->initialEquation(), QStringLiteral("1 + 2"));
    QVERIFY(!elementSlider->isVisible());

    ModelElementEditorDialog typeEditor(controller, rate);
    auto *type = typeEditor.findChild<QComboBox *>(QStringLiteral("definitionType"));
    auto *typeParameter = typeEditor.findChild<QCheckBox *>(QStringLiteral("modelParameter"));
    QVERIFY(type && typeParameter);
    type->setCurrentIndex(type->findData(static_cast<int>(ElementKind::Data)));
    QVERIFY(typeParameter->isEnabled());
    typeParameter->setChecked(false);
    typeEditor.accept();
    QCOMPARE(controller->document().find(rate)->kind(), ElementKind::Data);
    QVERIFY(!controller->document().isModelParameter(rate));
}

void TestSliderGroups::lookupParameterControls()
{
    MainWindow window;
    window.show();
    QVERIFY(QTest::qWaitForWindowExposed(&window));
    auto *controller = window.findChild<DocumentController *>();
    auto *scene = window.findChild<DiagramScene *>();
    const EntityId rate = createModelParameter(*controller, QStringLiteral("rate"), QStringLiteral("2"), QPointF());
    const EntityId lookup = createLookupParameter(*controller, QStringLiteral("Demand Curve"), QPointF(180.0, 0.0));
    QVERIFY(rate && lookup);
    SliderGroupDefinition::Data data;
    data.parameterIds = {rate, lookup};
    const EntityId first = controller->createSliderGroup(data, QPointF(300.0, 250.0));
    const EntityId second = controller->createSliderGroup(data, QPointF(700.0, 250.0));
    QVERIFY(first && second);
    const QList<SliderGroupItem *> panels = sliderItems(scene);
    QCOMPARE(panels.size(), 2);
    QCOMPARE(panels[0]->widget()->rowCount(), 2);
    QVERIFY(qobject_cast<ModelParameterSlider *>(panels[0]->widget()->controlAt(0)));
    auto *choiceControl = qobject_cast<ModelParameterChoice *>(panels[0]->widget()->controlAt(1));
    auto *otherChoiceControl = qobject_cast<ModelParameterChoice *>(panels[1]->widget()->controlAt(1));
    QVERIFY(choiceControl && otherChoiceControl);
    QComboBox *choice = choiceControl->findChild<QComboBox *>(QStringLiteral("modelParameterChoice"));
    QComboBox *otherChoice = otherChoiceControl->findChild<QComboBox *>(QStringLiteral("modelParameterChoice"));
    QVERIFY(choice && otherChoice);
    QCOMPARE(choice->count(), 2);
    QCOMPARE(choice->currentData().toString(), QStringLiteral("base"));
    QCOMPARE(choice->cursor().shape(), Qt::PointingHandCursor);
    QCOMPARE(choiceControl->findChild<QLabel *>(QStringLiteral("modelParameterName"))->cursor().shape(),
        Qt::OpenHandCursor);
    auto *lookupItem = dynamic_cast<VariableItem *>(scene->item(lookup));
    QVERIFY(lookupItem && lookupItem->isModelParameter());
    QCOMPARE(lookupItem->parameterDisplayText(), QStringLiteral("Base"));
    QVERIFY(!lookupItem->valueRect().isEmpty());

    const int undoCount = controller->undoStack().count();
    const quint64 definitionRevision = controller->definitionRevision();
    const quint64 planRevision = controller->planRevision();
    choice->setCurrentIndex(choice->findData(QStringLiteral("high")));
    QCOMPARE(static_cast<const Lookup *>(controller->document().find(lookup))->alternatives().defaultChoiceKey(),
        QStringLiteral("base"));
    QCOMPARE(controller->undoStack().count(), undoCount);
    choice->showPopup();
    QTRY_VERIFY(choice->view()->isVisible());
    const QRect highRect = choice->view()->visualRect(choice->model()->index(choice->currentIndex(), 0));
    QVERIFY(!highRect.isEmpty());
    QWidget *popupViewport = choice->view()->viewport();
    const QPoint popupPoint = highRect.center();
    const QPoint popupGlobal = popupViewport->mapToGlobal(popupPoint);
    QMouseEvent popupPress(QEvent::MouseButtonPress, popupPoint, popupGlobal, Qt::LeftButton,
        Qt::LeftButton, Qt::NoModifier);
    QApplication::sendEvent(popupViewport, &popupPress);
    QMouseEvent popupRelease(QEvent::MouseButtonRelease, popupPoint, popupGlobal, Qt::LeftButton,
        Qt::NoButton, Qt::NoModifier);
    QApplication::sendEvent(popupViewport, &popupRelease);
    QTRY_COMPARE(static_cast<const Lookup *>(controller->document().find(lookup))->alternatives().defaultChoiceKey(),
        QStringLiteral("high"));
    QCOMPARE(controller->undoStack().count(), undoCount + 1);
    QCOMPARE(controller->definitionRevision(), definitionRevision);
    QCOMPARE(controller->planRevision(), planRevision);
    QCOMPARE(otherChoice->currentData().toString(), QStringLiteral("high"));
    QCOMPARE(lookupItem->parameterDisplayText(), QStringLiteral("High"));
    emit choice->activated(choice->currentIndex());
    QCOMPARE(controller->undoStack().count(), undoCount + 1);
    controller->undoStack().undo();
    QCOMPARE(otherChoice->currentData().toString(), QStringLiteral("base"));
    controller->undoStack().redo();
    QCOMPARE(otherChoice->currentData().toString(), QStringLiteral("high"));

    QAction *lock = window.findChild<QAction *>(QStringLiteral("lockAction"));
    lock->trigger();
    scene->clearSelection();
    scene->item(lookup)->setSelected(true);
    ModelParameterChoice *single = elementParameterChoice(scene);
    QVERIFY(single && single->isVisible());
    QCOMPARE(single->parameterId(), lookup);
    QVERIFY(single->findChild<QComboBox *>(QStringLiteral("modelParameterChoice"))->isEnabled());
    QVERIFY(choice->isEnabled());
    QPointer<ModelParameterChoice> replacedSingle = single;
    scene->clearSelection();
    scene->item(rate)->setSelected(true);
    QVERIFY(elementParameterSlider(scene));
    QTRY_VERIFY(replacedSingle.isNull());
    scene->clearSelection();
    scene->item(lookup)->setSelected(true);
    single = elementParameterChoice(scene);
    QVERIFY(single && single->isVisible());

    QVERIFY(controller->setLayerState(controller->document().view(kDefaultViewId).defaultLayerId(),
        true, true, true));
    QVERIFY(!single->isVisible());
    QVERIFY(!choice->isEnabled());
    QVERIFY(controller->setLayerState(controller->document().view(kDefaultViewId).defaultLayerId(),
        true, true, false));
    QVERIFY(single->isVisible());
    QVERIFY(choice->isEnabled());

    QVERIFY(controller->setModelParameter(lookup, false));
    QVERIFY(!single->isVisible());
    QVERIFY(!choice->isEnabled());
    QCOMPARE(choice->currentText(), QStringLiteral("—"));
    QVERIFY(static_cast<const SliderGroupDefinition *>(controller->document().find(first))->data().parameterIds.contains(lookup));
    QVERIFY(controller->setModelParameter(lookup, true));
    QVERIFY(single->isVisible());
    QVERIFY(choice->isEnabled());
    QCOMPARE(choice->currentData().toString(), QStringLiteral("high"));

    const auto *lookupDefinition = static_cast<const Lookup *>(controller->document().find(lookup));
    QVector<LookupAlternative> alternatives = lookupDefinition->alternatives().choices();
    alternatives[1] = LookupAlternative(QStringLiteral("high"), QStringLiteral("Base"),
        alternatives[1].definition());
    const auto renamed = LookupAlternatives::create(alternatives, QStringLiteral("high"));
    QVERIFY(renamed && controller->setLookupAlternatives(lookup, *renamed));
    QCOMPARE(choice->itemText(choice->findData(QStringLiteral("high"))), QStringLiteral("Base [high]"));
    QVERIFY(choice->itemData(choice->findData(QStringLiteral("high")), Qt::ToolTipRole).toString().contains(
        QStringLiteral("high")));
    const QString longName = QStringLiteral("Demand Curve With A Very Long Descriptive Name");
    controller->renameElement(lookup, longName);
    QLabel *choiceName = choiceControl->findChild<QLabel *>(QStringLiteral("modelParameterName"));
    QVERIFY(choiceName);
    QCOMPARE(choiceName->toolTip(), longName);
    QVERIFY(choiceName->text().size() < longName.size());

    controller->removeElements({lookup});
    QVERIFY(!single->isVisible());
    QCOMPARE(panels[0]->widget()->rowCount(), 1);
    QVERIFY(!static_cast<const SliderGroupDefinition *>(controller->document().find(first))->data().parameterIds.contains(lookup));
}

void TestSliderGroups::lookupCreationSettingsAndPersistence()
{
    MainWindow window;
    window.show();
    QVERIFY(QTest::qWaitForWindowExposed(&window));
    auto *controller = window.findChild<DocumentController *>();
    auto *scene = window.findChild<DiagramScene *>();
    const EntityId rate = createModelParameter(*controller, QStringLiteral("rate"), QStringLiteral("2"), QPointF());
    const EntityId lookup = createLookupParameter(*controller, QStringLiteral("Demand Curve"), QPointF(180.0, 0.0));
    const EntityId plain = controller->createVariable(ElementKind::Variable, QPointF(360.0, 0.0));
    controller->renameElement(plain, QStringLiteral("plain"));
    controller->setEquation(plain, QStringLiteral("1"));
    QVERIFY(rate && lookup && plain);
    QAction *create = window.findChild<QAction *>(QStringLiteral("sliderGroupAction"));
    QVERIFY(create);
    QCOMPARE(create->text(), QStringLiteral("Parameter Panel"));

    scene->clearSelection();
    scene->item(lookup)->setSelected(true);
    const EntityId selectedOnly = scene->createElementAt(ElementKind::SliderGroup, QPointF(300.0, 250.0));
    QVERIFY(selectedOnly);
    QCOMPARE(static_cast<const SliderGroupDefinition *>(controller->document().find(selectedOnly))->data().parameterIds,
        (QVector<EntityId> {lookup}));
    scene->clearSelection();
    scene->item(plain)->setSelected(true);
    const EntityId all = scene->createElementAt(ElementKind::SliderGroup, QPointF(700.0, 250.0));
    QVERIFY(all);
    QCOMPARE(static_cast<const SliderGroupDefinition *>(controller->document().find(all))->data().parameterIds.size(), 2);

    const auto *group = static_cast<const SliderGroupDefinition *>(controller->document().find(all));
    SliderGroupSettingsDialog settings(controller, group->data());
    QCOMPARE(settings.windowTitle(), QStringLiteral("Parameter Panel Settings"));
    auto *list = settings.findChild<QListWidget *>(QStringLiteral("sliderGroupParameterList"));
    QVERIFY(list);
    QCOMPARE(list->count(), 2);
    bool foundLookup = false;
    for (int row = 0; row < list->count(); ++row) {
        QListWidgetItem *entry = list->item(row);
        if (entry->data(Qt::UserRole).toULongLong() == lookup) {
            foundLookup = true;
            QVERIFY(entry->toolTip().contains(QStringLiteral("Lookup Tables")));
            QVERIFY(entry->checkState() == Qt::Checked);
        }
    }
    QVERIFY(foundLookup);

    QTemporaryDir directory;
    QVERIFY(directory.isValid());
    const QString path = directory.filePath(QStringLiteral("parameters.qds"));
    QVERIFY(window.saveFile(path));
    MainWindow reopened;
    reopened.show();
    QVERIFY(QTest::qWaitForWindowExposed(&reopened));
    QVERIFY(reopened.openFile(path));
    const QList<SliderGroupItem *> restored = sliderItems(reopened.findChild<DiagramScene *>());
    QCOMPARE(restored.size(), 2);
    int choiceControls = 0;
    int numericControls = 0;
    for (SliderGroupItem *item : restored) {
        for (int row = 0; row < item->widget()->rowCount(); ++row) {
            if (qobject_cast<ModelParameterChoice *>(item->widget()->controlAt(row)))
                ++choiceControls;
            if (qobject_cast<ModelParameterSlider *>(item->widget()->controlAt(row)))
                ++numericControls;
        }
    }
    QCOMPARE(choiceControls, 2);
    QCOMPARE(numericControls, 1);
}

void TestSliderGroups::lookupControlLifetime()
{
    auto *controller = new DocumentController;
    const EntityId lookup = createLookupParameter(*controller, QStringLiteral("Demand Curve"), QPointF());
    QVERIFY(lookup);
    auto *choice = new ModelParameterChoice(controller);
    choice->selectParameter(lookup);
    QVERIFY(choice->isVisible());
    delete controller;
    QVERIFY(!choice->isVisible());
    delete choice;

    controller = new DocumentController;
    const EntityId selected = createLookupParameter(*controller, QStringLiteral("Demand Curve"), QPointF());
    auto *scene = new DiagramScene(controller);
    scene->setEditingLocked(true);
    scene->item(selected)->setSelected(true);
    QPointer<ModelParameterChoice> single = elementParameterChoice(scene);
    QVERIFY(single);
    controller->replaceDocument(Document());
    QTRY_VERIFY(single.isNull());
    delete scene;

    controller = new DocumentController;
    const EntityId remaining = createLookupParameter(*controller, QStringLiteral("Demand Curve"), QPointF());
    scene = new DiagramScene(controller);
    scene->setEditingLocked(true);
    scene->item(remaining)->setSelected(true);
    single = elementParameterChoice(scene);
    QVERIFY(single);
    delete controller;
    delete scene;
    QTRY_VERIFY(single.isNull());

    controller = new DocumentController;
    const EntityId finalLookup = createLookupParameter(*controller, QStringLiteral("Demand Curve"), QPointF());
    scene = new DiagramScene(controller);
    scene->setEditingLocked(true);
    scene->item(finalLookup)->setSelected(true);
    single = elementParameterChoice(scene);
    QVERIFY(single);
    delete scene;
    QTRY_VERIFY(single.isNull());
    delete controller;
}

QObject *createTestSliderGroups()
{
    return new TestSliderGroups;
}

#include "TestSliderGroups.moc"
