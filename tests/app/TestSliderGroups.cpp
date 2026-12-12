#include "DocumentController.h"
#include "DiagramScene.h"
#include "DiagramView.h"
#include "MainWindow.h"
#include "ScalarLiteralSlider.h"
#include "SliderGroupItem.h"
#include "SliderGroupSettingsDialog.h"
#include "SliderGroupWidget.h"

#include <QContextMenuEvent>
#include <QDockWidget>
#include <QGraphicsProxyWidget>
#include <QGraphicsSceneContextMenuEvent>
#include <QLabel>
#include <QLayout>
#include <QListWidget>
#include <QMenu>
#include <QMouseEvent>
#include <QScrollArea>
#include <QSlider>
#include <QTemporaryDir>
#include <QTimer>
#include <QToolBar>
#include <QtTest>

using namespace qds::core;

namespace {

EntityId createLiteral(DocumentController &controller, const QString &name, const QString &value,
    const QPointF &position)
{
    const EntityId id = controller.createVariable(ElementKind::Variable, position);
    controller.renameElement(id, name);
    controller.setEquation(id, value);
    return id;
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
};

void TestSliderGroups::controllerLifecycle()
{
    DocumentController controller;
    const EntityId rate = createLiteral(controller, QStringLiteral("rate"), QStringLiteral("2"), QPointF());
    const EntityId coverage = createLiteral(controller, QStringLiteral("coverage"), QStringLiteral("3"), QPointF(100.0, 0.0));
    SliderGroupDefinition::Data data;
    data.literalIds = {rate, coverage};
    const EntityId first = controller.createSliderGroup(data, QPointF(300.0, 200.0));
    const EntityId second = controller.createSliderGroup(data, QPointF(650.0, 200.0));
    QVERIFY(first != 0 && second != 0 && first != second);

    SliderGroupDefinition::Data updated = data;
    updated.literalIds = {coverage};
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

    QVERIFY(controller.copyElementsToView(copy, {second}));

    const auto clipboard = controller.copyElements({rate, coverage, second});
    const QVector<EntityId> pasted = controller.pasteClipboard(clipboard, QPointF(30.0, 40.0));
    QCOMPARE(pasted.size(), 3);
    const SliderGroupDefinition *pastedGroup = nullptr;
    for (EntityId id : pasted) {
        if (controller.document().find(id)->kind() == ElementKind::SliderGroup)
            pastedGroup = static_cast<const SliderGroupDefinition *>(controller.document().find(id));
    }
    QVERIFY(pastedGroup);
    QCOMPARE(pastedGroup->data().literalIds.size(), 2);
    QVERIFY(!pastedGroup->data().literalIds.contains(rate));
    QVERIFY(!pastedGroup->data().literalIds.contains(coverage));
    for (EntityId literal : pastedGroup->data().literalIds)
        QVERIFY(controller.document().isScalarLiteralVariable(literal));

    controller.removeElements({rate});
    for (const ViewDefinition *view : controller.document().views()) {
        for (const DocumentElement *element : view->projectedElements()) {
            if (element->kind() != ElementKind::SliderGroup)
                continue;
            const auto *group = static_cast<const SliderGroupDefinition *>(element);
            QVERIFY(!group->data().literalIds.contains(rate));
        }
    }
    QVERIFY(static_cast<const SliderGroupDefinition *>(controller.document().find(first))->data().literalIds.contains(coverage));
    QVERIFY(static_cast<const SliderGroupDefinition *>(controller.document().find(second))->data().literalIds.contains(coverage));
    controller.undoStack().undo();
    QVERIFY(controller.document().find(rate));
    QCOMPARE(static_cast<const SliderGroupDefinition *>(controller.document().find(second))->data(), data);
    controller.undoStack().redo();
    QVERIFY(!controller.document().find(rate));
    QVERIFY(!static_cast<const SliderGroupDefinition *>(controller.document().find(second))->data().literalIds.contains(rate));
}

void TestSliderGroups::panelLayoutAndSynchronization()
{
    MainWindow window;
    window.show();
    QVERIFY(QTest::qWaitForWindowExposed(&window));
    auto *controller = window.findChild<DocumentController *>();
    auto *scene = window.findChild<DiagramScene *>();
    const EntityId rate = createLiteral(*controller, QStringLiteral("rate"), QStringLiteral("2"), QPointF());
    const EntityId coverage = createLiteral(*controller, QStringLiteral("coverage"), QStringLiteral("3"), QPointF(100.0, 0.0));
    SliderGroupDefinition::Data data;
    data.literalIds = {rate, coverage};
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

    ScalarLiteralSlider *firstSlider = items[0]->widget()->sliderAt(0);
    ScalarLiteralSlider *otherSlider = items[1]->widget()->sliderAt(0);
    QSlider *input = firstSlider->findChild<QSlider *>(QStringLiteral("scalarLiteralSlider"));
    QSlider *otherInput = otherSlider->findChild<QSlider *>(QStringLiteral("scalarLiteralSlider"));
    QVERIFY(input && otherInput);
    QLabel *name = firstSlider->findChild<QLabel *>(QStringLiteral("scalarLiteralName"));
    QVERIFY(name);
    QCOMPARE(input->cursor().shape(), Qt::SizeHorCursor);
    QCOMPARE(name->cursor().shape(), Qt::OpenHandCursor);
    QCOMPARE(firstSlider->layout()->count(), 2);
    QVERIFY(firstSlider->findChild<QLabel *>(QStringLiteral("scalarLiteralCompactValue"))->isVisible());
    QVERIFY(!firstSlider->findChild<QLabel *>(QStringLiteral("scalarLiteralMinimum"))->isVisible());
    QVERIFY(!firstSlider->findChild<QLabel *>(QStringLiteral("scalarLiteralMaximum"))->isVisible());
    const quint64 compilationRevision = controller->compilationRevision();
    input->setValue(input->maximum());
    QCOMPARE(static_cast<const ModelElement *>(controller->document().find(rate))->equation(), QStringLiteral("4"));
    QCOMPARE(input->value(), otherInput->value());
    QCOMPARE(otherSlider->findChild<QLabel *>(QStringLiteral("scalarLiteralCompactValue"))->text(), QStringLiteral("4"));
    QCOMPARE(controller->compilationRevision(), compilationRevision);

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
    const EntityId rate = createLiteral(*controller, QStringLiteral("rate"), QStringLiteral("2"), QPointF());
    const EntityId coverage = createLiteral(*controller, QStringLiteral("coverage"), QStringLiteral("3"), QPointF(100.0, 0.0));
    SliderGroupDefinition::Data data;
    data.literalIds = {rate, coverage};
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
            auto *variables = dialog->findChild<QListWidget *>(QStringLiteral("sliderGroupVariableList"));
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
    QCOMPARE(item->widget()->sliderAt(0)->variableId(), coverage);
    QCOMPARE(static_cast<const SliderGroupDefinition *>(controller->document().find(id))->data().literalIds,
        (QVector<EntityId> {coverage}));

    QSlider *slider = item->widget()->sliderAt(0)->findChild<QSlider *>(QStringLiteral("scalarLiteralSlider"));
    QAction *lockAction = window.findChild<QAction *>(QStringLiteral("lockAction"));
    lockAction->trigger();
    QVERIFY(scene->editingLocked());
    QVERIFY(slider->isEnabled());
    const QPointF lockedPosition = item->pos();
    QLabel *name = item->widget()->sliderAt(0)->findChild<QLabel *>(QStringLiteral("scalarLiteralName"));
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
    createLiteral(*controller, QStringLiteral("rate"), QStringLiteral("2"), QPointF());
    createLiteral(*controller, QStringLiteral("coverage"), QStringLiteral("3"), QPointF(100.0, 0.0));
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

QObject *createTestSliderGroups()
{
    return new TestSliderGroups;
}

#include "TestSliderGroups.moc"
