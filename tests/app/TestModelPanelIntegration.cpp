#include "DefinitionEditorDialogs.h"
#include "DiagramScene.h"
#include "DiagramView.h"
#include "DocumentController.h"
#include "MainWindow.h"
#include "ModelPanel.h"

#include <QComboBox>
#include <QContextMenuEvent>
#include <QDropEvent>
#include <QDragEnterEvent>
#include <QLineEdit>
#include <QMenu>
#include <QMessageBox>
#include <QMimeData>
#include <QPushButton>
#include <QTimer>
#include <QTreeWidget>

#include <QtTest>

using namespace qds::core;

class TestModelPanelIntegration : public QObject
{
    Q_OBJECT

private slots:
    void nonemptyCategoriesAndSearch();
    void unifiedNewDefinitionsAndCancel();
    void mimeDropAndRepeatNoOp();
    void editingHistoryAndClipboardKeepPanelAndSceneConsistent();
    void showFlowCloudLayersAndFailure();
    void addToViewCloudConfirmation();
};

void TestModelPanelIntegration::nonemptyCategoriesAndSearch()
{
    DocumentController controller;
    ModelPanel panel(&controller);
    auto *tree = panel.findChild<QTreeWidget *>(QStringLiteral("modelTree"));
    auto *filter = panel.findChild<QLineEdit *>(QStringLiteral("modelFilter"));
    QVERIFY(tree && filter);
    QCOMPARE(tree->topLevelItemCount(), 7);
    for (int index = 0; index < tree->topLevelItemCount(); ++index)
        QVERIFY(tree->topLevelItem(index)->isHidden());
    const EntityId stock = controller.createVariable(ElementKind::Stock, QPointF());
    int visible = 0;
    for (int index = 0; index < tree->topLevelItemCount(); ++index) {
        if (!tree->topLevelItem(index)->isHidden()) {
            ++visible;
            QVERIFY(tree->topLevelItem(index)->text(0).startsWith(QStringLiteral("Stocks")));
        }
    }
    QCOMPARE(visible, 1);
    filter->setText(QStringLiteral("no match"));
    for (int index = 0; index < tree->topLevelItemCount(); ++index)
        QVERIFY(tree->topLevelItem(index)->isHidden());
    filter->clear();
    QCOMPARE(tree->currentItem(), nullptr);
    controller.removeElements({stock});
    for (int index = 0; index < tree->topLevelItemCount(); ++index)
        QVERIFY(tree->topLevelItem(index)->isHidden());
    controller.undoStack().undo();
    visible = 0;
    for (int index = 0; index < tree->topLevelItemCount(); ++index)
        visible += tree->topLevelItem(index)->isHidden() ? 0 : 1;
    QCOMPARE(visible, 1);
}

void TestModelPanelIntegration::unifiedNewDefinitionsAndCancel()
{
    MainWindow window;
    auto *controller = window.findChild<DocumentController *>();
    auto *panel = window.findChild<ModelPanel *>();
    auto *tree = window.findChild<QTreeWidget *>(QStringLiteral("modelTree"));
    auto *filter = window.findChild<QLineEdit *>(QStringLiteral("modelFilter"));
    QVERIFY(controller && panel && tree && filter);
    filter->setText(QStringLiteral("force blank"));
    QStringList newActions;
    QTimer::singleShot(0, &window, [&newActions]() {
        auto *menu = qobject_cast<QMenu *>(QApplication::activePopupWidget());
        if (!menu)
            return;
        auto *newMenu = menu->findChild<QMenu *>(QStringLiteral("newDefinitionMenu"));
        if (newMenu) {
            for (QAction *action : newMenu->actions())
                newActions.push_back(action->text());
        }
        menu->close();
    });
    const QPoint position(tree->viewport()->width() - 3, tree->viewport()->height() - 3);
    QContextMenuEvent context(QContextMenuEvent::Mouse, position, tree->viewport()->mapToGlobal(position));
    QApplication::sendEvent(tree->viewport(), &context);
    QCOMPARE(newActions, QStringList({QStringLiteral("Stock"), QStringLiteral("Variable"), QStringLiteral("Lookup"),
        QStringLiteral("Data"), QStringLiteral("Macro"), QStringLiteral("Assertion")}));

    const ElementKind kinds[] = {ElementKind::Stock, ElementKind::Variable, ElementKind::Lookup, ElementKind::Data};
    for (ElementKind kind : kinds) {
        QTimer::singleShot(0, &window, []() {
            if (auto *dialog = qobject_cast<ModelElementEditorDialog *>(QApplication::activeModalWidget()))
                dialog->accept();
        });
        emit panel->newDefinitionRequested(kind);
        QVERIFY(controller->undoStack().count() > 0);
        bool created = false;
        for (const DocumentElement &element : controller->document().elements())
            created = created || element.kind() == kind;
        QVERIFY(created);
        controller->undoStack().undo();
    }
    for (ElementKind kind : kinds) {
        const int before = std::distance(controller->document().elements().begin(), controller->document().elements().end());
        QTimer::singleShot(0, &window, []() {
            if (auto *dialog = qobject_cast<ModelElementEditorDialog *>(QApplication::activeModalWidget()))
                dialog->reject();
        });
        emit panel->newDefinitionRequested(kind);
        QCOMPARE(std::distance(controller->document().elements().begin(), controller->document().elements().end()), before);
    }

    QTimer::singleShot(0, &window, []() {
        if (auto *dialog = qobject_cast<MacroEditorDialog *>(QApplication::activeModalWidget()))
            dialog->accept();
    });
    emit panel->macroActivated(MacroSignature {});
    QCOMPARE(controller->document().macros().size(), 1);
    QTimer::singleShot(0, &window, []() {
        if (auto *dialog = qobject_cast<AssertionEditorDialog *>(QApplication::activeModalWidget()))
            dialog->accept();
    });
    emit panel->assertionActivated(QString());
    QCOMPARE(controller->document().assertions().size(), std::size_t(1));
}

void TestModelPanelIntegration::mimeDropAndRepeatNoOp()
{
    MainWindow window;
    window.show();
    QVERIFY(QTest::qWaitForWindowExposed(&window));
    auto *controller = window.findChild<DocumentController *>();
    auto *view = window.findChild<DiagramView *>();
    auto *tree = window.findChild<QTreeWidget *>(QStringLiteral("modelTree"));
    QVERIFY(controller && view && tree);
    QVERIFY(tree->dragEnabled());
    const EntityId stock = controller->createVariable(ElementKind::Stock, QPointF());
    controller->removeProjections({stock});
    QMimeData mime;
    mime.setData(QString::fromLatin1(kModelElementMimeType), QByteArray::number(static_cast<qulonglong>(stock)));
    const QPointF position = view->viewport()->rect().center();
    QDragEnterEvent enter(position.toPoint(), Qt::CopyAction, &mime, Qt::LeftButton, Qt::NoModifier);
    QApplication::sendEvent(view->viewport(), &enter);
    QDropEvent drop(position, Qt::CopyAction, &mime, Qt::LeftButton, Qt::NoModifier);
    QApplication::sendEvent(view->viewport(), &drop);
    QVERIFY(drop.isAccepted());
    QVERIFY(controller->document().view(kDefaultViewId).isProjected(stock));
    const int commands = controller->undoStack().count();
    QApplication::sendEvent(view->viewport(), &drop);
    QCOMPARE(controller->undoStack().count(), commands);
    controller->undoStack().undo();
    QVERIFY(!controller->document().view(kDefaultViewId).isProjected(stock));

    const EntityId cloud = controller->createCloud(QPointF(300.0, 0.0));
    const EntityId flow = controller->createFlow(cloud, stock);
    controller->removeProjections({flow});
    QMimeData invalid;
    invalid.setData(QString::fromLatin1(kModelElementMimeType), QByteArray::number(static_cast<qulonglong>(flow)));
    QDropEvent flowDrop(position, Qt::CopyAction, &invalid, Qt::LeftButton, Qt::NoModifier);
    QApplication::sendEvent(view->viewport(), &flowDrop);
    QVERIFY(!controller->document().view(kDefaultViewId).isProjected(flow));
}

void TestModelPanelIntegration::editingHistoryAndClipboardKeepPanelAndSceneConsistent()
{
    DocumentController controller;
    DiagramScene scene(&controller);
    ModelPanel panel(&controller);
    auto *tree = panel.findChild<QTreeWidget *>(QStringLiteral("modelTree"));
    QVERIFY(tree);
    const auto itemFor = [tree](EntityId id) -> QTreeWidgetItem * {
        for (int category = 0; category < tree->topLevelItemCount(); ++category) {
            QTreeWidgetItem *parent = tree->topLevelItem(category);
            for (int row = 0; row < parent->childCount(); ++row) {
                QTreeWidgetItem *item = parent->child(row);
                if (item->data(0, Qt::UserRole).toULongLong() == id)
                    return item;
            }
        }
        return nullptr;
    };

    const EntityId stock = controller.createVariable(ElementKind::Stock, QPointF());
    controller.renameElement(stock, QStringLiteral("Alpha"));
    QVERIFY(itemFor(stock));
    controller.renameElement(stock, QStringLiteral("Zulu"));
    QCOMPARE(itemFor(stock)->text(0), QStringLiteral("Zulu"));
    controller.undoStack().undo();
    QCOMPARE(itemFor(stock)->text(0), QStringLiteral("Alpha"));
    controller.undoStack().redo();
    QCOMPARE(itemFor(stock)->text(0), QStringLiteral("Zulu"));

    const ClipboardData clipboard = controller.copyElements({stock});
    const QVector<EntityId> pasted = controller.pasteClipboard(clipboard, QPointF(200.0, 100.0));
    QCOMPARE(pasted.size(), 1);
    QVERIFY(pasted.front() != stock);
    const auto *copy = static_cast<const ModelElement *>(controller.document().find(pasted.front()));
    QVERIFY(itemFor(pasted.front()));
    QCOMPARE(itemFor(pasted.front())->text(0), copy->displayName());
    QVERIFY(scene.item(pasted.front()));
    controller.undoStack().undo();
    QVERIFY(!controller.document().find(pasted.front()));
    QVERIFY(!itemFor(pasted.front()));
    QVERIFY(!scene.item(pasted.front()));
    controller.undoStack().redo();
    QVERIFY(controller.document().find(pasted.front()));
    QVERIFY(itemFor(pasted.front()));
    QVERIFY(scene.item(pasted.front()));

    controller.removeElements({stock});
    QVERIFY(!itemFor(stock));
    QVERIFY(!scene.item(stock));
    controller.undoStack().undo();
    QVERIFY(itemFor(stock));
    QCOMPARE(itemFor(stock)->text(0), QStringLiteral("Zulu"));
    QVERIFY(scene.item(stock));
    controller.undoStack().redo();
    QVERIFY(!itemFor(stock));
    QVERIFY(!scene.item(stock));
}

void TestModelPanelIntegration::showFlowCloudLayersAndFailure()
{
    MainWindow window;
    window.show();
    QVERIFY(QTest::qWaitForWindowExposed(&window));
    auto *controller = window.findChild<DocumentController *>();
    auto *panel = window.findChild<ModelPanel *>();
    QVERIFY(controller && panel);
    const EntityId stock = controller->createVariable(ElementKind::Stock, QPointF(100.0, 100.0));
    const EntityId cloud = controller->createCloud(QPointF(400.0, 100.0));
    const EntityId flow = controller->createFlow(stock, cloud);
    controller->removeProjections({flow, cloud});
    emit panel->showFlowRequested(flow);
    QVERIFY(controller->document().view(kDefaultViewId).isProjected(flow));
    QVERIFY(controller->document().view(kDefaultViewId).isProjected(cloud));
    controller->undoStack().undo();
    QVERIFY(!controller->document().view(kDefaultViewId).isProjected(flow));
    QVERIFY(!controller->document().view(kDefaultViewId).isProjected(cloud));

    const LayerId hidden = controller->createLayer(QStringLiteral("Hidden"));
    emit panel->showFlowRequested(flow);
    controller->removeProjections({flow});
    controller->setElementsLayer({cloud}, hidden);
    controller->setLayerState(hidden, false, true, false);
    emit panel->showFlowRequested(flow);
    QVERIFY(controller->document().view(kDefaultViewId).isProjected(flow));
    QVERIFY(!controller->document().view(kDefaultViewId).findLayer(hidden)->visible);
    QCOMPARE(controller->document().view(kDefaultViewId).layerId(cloud), hidden);

    controller->removeProjections({stock});
    QVERIFY(!controller->document().view(kDefaultViewId).isProjected(flow));
    const int commands = controller->undoStack().count();
    emit panel->showFlowRequested(flow);
    QVERIFY(!controller->document().view(kDefaultViewId).isProjected(flow));
    QCOMPARE(controller->undoStack().count(), commands);
}

void TestModelPanelIntegration::addToViewCloudConfirmation()
{
    MainWindow window;
    window.show();
    QVERIFY(QTest::qWaitForWindowExposed(&window));
    auto *controller = window.findChild<DocumentController *>();
    auto *scene = window.findChild<DiagramScene *>();
    QVERIFY(controller && scene);
    const EntityId stock = controller->createVariable(ElementKind::Stock, QPointF());
    const EntityId cloud = controller->createCloud(QPointF(300.0, 0.0));
    const EntityId flow = controller->createFlow(stock, cloud);
    const ViewId target = controller->createView(QStringLiteral("Target"));
    controller->setActiveViewId(kDefaultViewId);
    QVERIFY(scene->item(stock));
    QVERIFY(scene->item(flow));
    scene->item(stock)->setSelected(true);
    scene->item(flow)->setSelected(true);
    QTimer::singleShot(0, &window, []() {
        if (auto *prompt = qobject_cast<QMessageBox *>(QApplication::activeModalWidget()))
            prompt->reject();
    });
    QVERIFY(!scene->addSelectedToView(target));
    QVERIFY(!controller->document().view(target).isProjected(flow));
    QVERIFY(!controller->document().view(target).isProjected(cloud));

    QTimer::singleShot(0, &window, []() {
        if (auto *prompt = qobject_cast<QMessageBox *>(QApplication::activeModalWidget()))
            prompt->button(QMessageBox::Yes)->click();
    });
    QVERIFY(scene->addSelectedToView(target));
    QVERIFY(controller->document().view(target).isProjected(stock));
    QVERIFY(controller->document().view(target).isProjected(flow));
    QVERIFY(controller->document().view(target).isProjected(cloud));

    const ViewId changed = controller->createView(QStringLiteral("Changed target"));
    controller->setActiveViewId(kDefaultViewId);
    QTimer::singleShot(0, &window, [controller, changed]() {
        controller->setActiveViewId(changed);
        controller->setLayerState(controller->document().view(changed).defaultLayerId(), false, true, false);
        controller->setActiveViewId(kDefaultViewId);
        if (auto *prompt = qobject_cast<QMessageBox *>(QApplication::activeModalWidget()))
            prompt->button(QMessageBox::Yes)->click();
    });
    QVERIFY(!scene->addSelectedToView(changed));
    QVERIFY(!controller->document().view(changed).isProjected(flow));
    controller->setActiveViewId(changed);
    controller->setLayerState(controller->document().view(changed).defaultLayerId(), true, true, false);
    controller->setActiveViewId(kDefaultViewId);

    const ViewId flowOnly = controller->createView(QStringLiteral("Flow only"));
    controller->setActiveViewId(kDefaultViewId);
    QVERIFY(controller->addElementsToView(flowOnly, {stock}));
    scene->clearSelection();
    QVERIFY(scene->item(flow));
    scene->item(flow)->setSelected(true);
    QVERIFY(scene->addSelectedToView(flowOnly));
    QVERIFY(controller->document().view(flowOnly).isProjected(flow));
    QVERIFY(controller->document().view(flowOnly).isProjected(cloud));
}

QObject *createTestModelPanelIntegration()
{
    return new TestModelPanelIntegration;
}

#include "TestModelPanelIntegration.moc"
