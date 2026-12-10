#include "CausalAnalysisDialog.h"
#include "DiagramScene.h"
#include "DiagramView.h"
#include "DocumentController.h"
#include "MainWindow.h"

#include <QAction>
#include <QInputDialog>
#include <QLineEdit>
#include <QMenu>
#include <QSignalSpy>
#include <QTabBar>
#include <QTemporaryDir>
#include <QTimer>
#include <QtTest>

using namespace qds::core;

namespace {

class ViewMenuActionTrigger : public QObject
{
public:
    explicit ViewMenuActionTrigger(QString name)
        : m_name(std::move(name))
    {
    }

    bool eventFilter(QObject *watched, QEvent *event) override
    {
        auto *menu = qobject_cast<QMenu *>(watched);
        if (!menu || event->type() != QEvent::Show)
            return false;
        QAction *action = menu->findChild<QAction *>(m_name);
        if (!action)
            return false;
        triggered = true;
        QTimer::singleShot(0, menu, [menu, action]() {
            action->trigger();
            menu->close();
        });
        return false;
    }

    bool triggered = false;

private:
    QString m_name;
};

} // namespace

class TestViews : public QObject
{
    Q_OBJECT

private slots:
    void viewCommandsAndUndo();
    void sharedAndPrivateDuplication();
    void globalDeletionAcrossViews();
    void mainWindowTabsAndSceneSwitch();
    void viewTabContextActions();
    void workspaceRestoresActiveView();
    void analysisActivationFindsProjection();
};

void TestViews::viewCommandsAndUndo()
{
    DocumentController controller;
    QSignalSpy activeSpy(&controller, &DocumentController::activeViewChanged);
    const EntityId first = controller.createVariable(ElementKind::Variable, {10.0, 20.0});
    const EntityId second = controller.createVariable(ElementKind::Variable, {200.0, 20.0});
    const quint64 simulationRevision = controller.simulationRevision();
    const quint64 compilationRevision = controller.compilationRevision();

    const ViewId empty = controller.createView(QStringLiteral("Empty"));
    QVERIFY(empty != 0);
    QCOMPARE(controller.activeViewId(), empty);
    QCOMPARE(activeSpy.count(), 1);
    QVERIFY(controller.document().view(empty).projectedElements().isEmpty());
    QCOMPARE(controller.simulationRevision(), simulationRevision);
    QCOMPARE(controller.compilationRevision(), compilationRevision);
    QVERIFY(!controller.setActiveViewId(999999));
    QCOMPARE(controller.activeViewId(), empty);

    controller.undoStack().undo();
    QCOMPARE(controller.activeViewId(), kDefaultViewId);
    QCOMPARE(controller.document().views().size(), 1);
    controller.undoStack().redo();
    QCOMPARE(controller.activeViewId(), empty);
    QCOMPARE(controller.document().views().size(), 2);

    QVERIFY(controller.addProjection(first, {30.0, 40.0}));
    QVERIFY(controller.addProjection(second, {230.0, 40.0}));
    const EntityId connector = controller.createConnector(first, second, ConnectorPolarity::Positive);
    QVERIFY(connector != 0);
    QVERIFY(!controller.document().view(kDefaultViewId).isProjected(connector));
    QVERIFY(controller.document().view(empty).isProjected(connector));
    const EntityId comment = controller.createComment(QStringLiteral("Private"), {100.0, 150.0});
    QVERIFY(comment != 0);

    QVERIFY(controller.renameView(empty, QStringLiteral("Analysis")));
    QCOMPARE(controller.document().view(empty).name(), QStringLiteral("Analysis"));
    controller.undoStack().undo();
    QCOMPARE(controller.document().view(empty).name(), QStringLiteral("Empty"));
    controller.undoStack().redo();

    QVERIFY(controller.moveView(empty, 0));
    QCOMPARE(controller.document().views().front()->id(), empty);
    controller.undoStack().undo();
    QCOMPARE(controller.document().views().back()->id(), empty);
    controller.undoStack().redo();

    QVERIFY(controller.deleteView(empty));
    QCOMPARE(controller.activeViewId(), kDefaultViewId);
    QVERIFY(controller.document().find(first));
    QVERIFY(controller.document().find(second));
    QVERIFY(!controller.document().find(connector));
    QVERIFY(!controller.document().find(comment));
    controller.undoStack().undo();
    QCOMPARE(controller.activeViewId(), empty);
    QVERIFY(controller.document().find(connector));
    QVERIFY(controller.document().find(comment));
    QVERIFY(controller.document().view(empty).isProjected(connector));
    QCOMPARE(controller.document().view(empty).position(first), Vec2({30.0, 40.0}));
    controller.undoStack().redo();
    QVERIFY(!controller.document().find(connector));
    QVERIFY(!controller.document().find(comment));
    QVERIFY(!controller.deleteView(kDefaultViewId));
    QCOMPARE(controller.simulationRevision(), simulationRevision);
    QCOMPARE(controller.compilationRevision(), compilationRevision);
}

void TestViews::sharedAndPrivateDuplication()
{
    DocumentController controller;
    const EntityId stock = controller.createVariable(ElementKind::Stock, {0.0, 0.0});
    const EntityId auxiliary = controller.createVariable(ElementKind::Variable, {200.0, 0.0});
    const EntityId connector = controller.createConnector(auxiliary, stock);
    const EntityId comment = controller.createComment(QStringLiteral("Note"), {50.0, 100.0});
    const EntityId loop = controller.createLoopIdentifier(LoopKind::Balancing,
        LoopDirection::Clockwise, QStringLiteral("Loop"), {100.0, 150.0});
    const LayerId overlay = controller.createLayer(QStringLiteral("Overlay"));
    controller.setElementsLayer({stock}, overlay);
    const quint64 compilationRevision = controller.compilationRevision();

    const ViewId copy = controller.duplicateView(kDefaultViewId);
    QVERIFY(copy != 0);
    QCOMPARE(controller.activeViewId(), copy);
    const ViewDefinition &source = controller.document().view(kDefaultViewId);
    const ViewDefinition &target = controller.document().view(copy);
    QVERIFY(target.isProjected(stock));
    QVERIFY(target.isProjected(auxiliary));
    QVERIFY(target.isProjected(connector));
    QVERIFY(target.layerId(stock) != overlay);
    QCOMPARE(target.layers().size(), source.layers().size());

    EntityId copiedComment = 0;
    EntityId copiedLoop = 0;
    for (const DocumentElement *element : target.projectedElements()) {
        if (element->kind() == ElementKind::Comment)
            copiedComment = element->id();
        if (element->kind() == ElementKind::LoopIdentifier)
            copiedLoop = element->id();
    }
    QVERIFY(copiedComment != 0 && copiedComment != comment);
    QVERIFY(copiedLoop != 0 && copiedLoop != loop);

    controller.moveElements({{stock, QPointF(300.0, 400.0)}});
    QCOMPARE(target.position(stock), Vec2({300.0, 400.0}));
    QCOMPARE(source.position(stock), Vec2({0.0, 0.0}));
    controller.undoStack().undo();
    QCOMPARE(target.position(stock), Vec2({0.0, 0.0}));

    QVERIFY(controller.renameElement(stock, QStringLiteral("Shared stock")));
    QCOMPARE(static_cast<const ModelElement *>(controller.document().find(stock))->displayName(),
        QStringLiteral("Shared stock"));
    QVERIFY(controller.compilationRevision() > compilationRevision);

    QVERIFY(controller.deleteView(copy));
    QVERIFY(controller.document().find(stock));
    QVERIFY(controller.document().find(connector));
    QVERIFY(controller.document().find(comment));
    QVERIFY(!controller.document().find(copiedComment));
    QVERIFY(!controller.document().find(copiedLoop));
    controller.undoStack().undo();
    QVERIFY(controller.document().find(copiedComment));
    QVERIFY(controller.document().find(copiedLoop));
    QVERIFY(controller.document().view(copy).isProjected(connector));
}

void TestViews::globalDeletionAcrossViews()
{
    DocumentController controller;
    const EntityId first = controller.createVariable(ElementKind::Variable, {0.0, 0.0});
    const EntityId second = controller.createVariable(ElementKind::Variable, {200.0, 0.0});
    const EntityId connector = controller.createConnector(first, second);
    const ViewId copy = controller.duplicateView(kDefaultViewId);
    controller.moveElements({{first, QPointF(50.0, 80.0)}});

    controller.removeElements({first});
    QVERIFY(!controller.document().find(first));
    QVERIFY(!controller.document().find(connector));
    QVERIFY(controller.document().find(second));
    QVERIFY(!controller.document().view(kDefaultViewId).isProjected(first));
    QVERIFY(!controller.document().view(copy).isProjected(first));

    controller.undoStack().undo();
    QVERIFY(controller.document().find(first));
    QVERIFY(controller.document().find(connector));
    QVERIFY(controller.document().view(kDefaultViewId).isProjected(first));
    QVERIFY(controller.document().view(copy).isProjected(first));
    QCOMPARE(controller.document().view(kDefaultViewId).position(first), Vec2({0.0, 0.0}));
    QCOMPARE(controller.document().view(copy).position(first), Vec2({50.0, 80.0}));
    controller.undoStack().redo();
    QVERIFY(!controller.document().find(first));
    QVERIFY(!controller.document().find(connector));
}

void TestViews::mainWindowTabsAndSceneSwitch()
{
    MainWindow window;
    auto *controller = window.findChild<DocumentController *>();
    auto *scene = window.findChild<DiagramScene *>();
    auto *view = window.findChild<DiagramView *>();
    auto *tabs = window.findChild<QTabBar *>(QStringLiteral("viewTabBar"));
    QVERIFY(controller && scene && view && tabs);
    QCOMPARE(tabs->count(), 2);
    QCOMPARE(tabs->tabData(1).toULongLong(), qulonglong(0));

    const EntityId stock = controller->createVariable(ElementKind::Stock, {20.0, 30.0});
    scene->item(stock)->setSelected(true);
    view->setZoomFactor(1.4);
    view->centerOn(QPointF(100.0, 120.0));
    const ViewId second = controller->createView(QStringLiteral("Second"));
    QVERIFY(second != 0);
    QCOMPARE(tabs->count(), 3);
    QCOMPARE(tabs->tabText(1), QStringLiteral("Second"));
    QVERIFY(!scene->item(stock));

    QVERIFY(controller->addProjection(stock, {300.0, 400.0}));
    const EntityId secondOnly = controller->createVariable(ElementKind::Variable, {500.0, 400.0});
    view->setZoomFactor(0.75);
    QVERIFY(controller->setActiveViewId(kDefaultViewId));
    QVERIFY(scene->item(stock));
    QVERIFY(!scene->item(secondOnly));
    QVERIFY(scene->item(stock)->isSelected());
    QCOMPARE(controller->document().view(kDefaultViewId).position(stock), Vec2({20.0, 30.0}));
    QCOMPARE(view->zoomFactor(), 1.4);

    QVERIFY(controller->setActiveViewId(second));
    QVERIFY(scene->item(stock));
    QVERIFY(scene->item(secondOnly));
    QVERIFY(!scene->item(stock)->isSelected());
    QCOMPARE(view->zoomFactor(), 0.75);

    const int commandCount = controller->undoStack().count();
    tabs->setCurrentIndex(tabs->count() - 1);
    QCOMPARE(controller->document().views().size(), 3);
    QCOMPARE(tabs->count(), 4);
    QVERIFY(controller->undoStack().count() > commandCount);
    auto *previous = window.findChild<QAction *>(QStringLiteral("previousViewAction"));
    QVERIFY(previous);
    previous->trigger();
    QCOMPARE(controller->activeViewId(), second);
}

void TestViews::viewTabContextActions()
{
    MainWindow window;
    auto *controller = window.findChild<DocumentController *>();
    auto *tabs = window.findChild<QTabBar *>(QStringLiteral("viewTabBar"));
    QVERIFY(controller && tabs);
    const auto contextAction = [tabs](int index, const QString &name) {
        ViewMenuActionTrigger trigger(name);
        QApplication::instance()->installEventFilter(&trigger);
        const bool invoked = QMetaObject::invokeMethod(tabs, "customContextMenuRequested", Qt::DirectConnection,
            Q_ARG(QPoint, tabs->tabRect(index).center()));
        QApplication::instance()->removeEventFilter(&trigger);
        QVERIFY(invoked);
        QVERIFY(trigger.triggered);
    };

    contextAction(0, QStringLiteral("duplicateViewAction"));
    QCOMPARE(controller->document().views().size(), 2);
    const ViewId copy = controller->activeViewId();
    QCOMPARE(tabs->tabText(1), QStringLiteral("Default Copy"));

    contextAction(1, QStringLiteral("moveViewLeftAction"));
    QCOMPARE(controller->document().views().front()->id(), copy);
    QCOMPARE(tabs->currentIndex(), 0);
    contextAction(0, QStringLiteral("moveViewRightAction"));
    QCOMPARE(controller->document().views().back()->id(), copy);
    QCOMPARE(tabs->currentIndex(), 1);

    QTimer::singleShot(0, tabs, [this]() {
        auto *dialog = qobject_cast<QInputDialog *>(QApplication::activeModalWidget());
        QVERIFY(dialog);
        QLineEdit *edit = dialog->findChild<QLineEdit *>();
        QVERIFY(edit);
        edit->setText(QStringLiteral("Renamed"));
        dialog->accept();
    });
    QVERIFY(QMetaObject::invokeMethod(tabs, "tabBarDoubleClicked", Qt::DirectConnection, Q_ARG(int, 1)));
    QCOMPARE(controller->document().view(copy).name(), QStringLiteral("Renamed"));
    QCOMPARE(tabs->tabText(1), QStringLiteral("Renamed"));

    contextAction(1, QStringLiteral("closeViewAction"));
    QCOMPARE(controller->document().views().size(), 1);
    QCOMPARE(controller->activeViewId(), kDefaultViewId);
}

void TestViews::workspaceRestoresActiveView()
{
    QTemporaryDir directory;
    QVERIFY(directory.isValid());
    const QString path = directory.filePath(QStringLiteral("views.qds"));
    MainWindow window;
    auto *controller = window.findChild<DocumentController *>();
    auto *view = window.findChild<DiagramView *>();
    const EntityId stock = controller->createVariable(ElementKind::Stock, {10.0, 20.0});
    const ViewId second = controller->duplicateView(kDefaultViewId);
    controller->moveElements({{stock, QPointF(200.0, 250.0)}});
    view->setZoomFactor(1.25);
    view->centerOn(QPointF(300.0, 350.0));
    QVERIFY(window.saveFile(path));

    MainWindow restored;
    QVERIFY(restored.openFile(path));
    auto *loadedController = restored.findChild<DocumentController *>();
    auto *loadedScene = restored.findChild<DiagramScene *>();
    auto *loadedView = restored.findChild<DiagramView *>();
    auto *tabs = restored.findChild<QTabBar *>(QStringLiteral("viewTabBar"));
    QVERIFY(loadedController && loadedScene && loadedView && tabs);
    QCOMPARE(loadedController->document().views().size(), 2);
    QCOMPARE(loadedController->document().views()[1]->name(), QStringLiteral("Default Copy"));
    QCOMPARE(loadedController->activeViewId(), loadedController->document().views()[1]->id());
    QCOMPARE(tabs->currentIndex(), 1);
    QVERIFY(loadedScene->item(loadedController->document().findByName(QStringLiteral("Stock1"))->id()));
    QCOMPARE(loadedView->zoomFactor(), 1.25);
    QCOMPARE(loadedController->document().view(loadedController->activeViewId()).position(
        loadedController->document().findByName(QStringLiteral("Stock1"))->id()), Vec2({200.0, 250.0}));
}

void TestViews::analysisActivationFindsProjection()
{
    MainWindow window;
    auto *controller = window.findChild<DocumentController *>();
    auto *scene = window.findChild<DiagramScene *>();
    const EntityId stock = controller->createVariable(ElementKind::Stock, {0.0, 0.0});
    scene->item(stock)->setSelected(true);
    auto *causes = window.findChild<QAction *>(QStringLiteral("causesTreeAction"));
    QVERIFY(causes);
    causes->trigger();
    auto *dialog = window.findChild<CausalAnalysisDialog *>();
    QVERIFY(dialog);
    const ViewId empty = controller->createView(QStringLiteral("Empty"));
    QVERIFY(empty != 0);
    QVERIFY(!scene->item(stock));
    QVERIFY(QMetaObject::invokeMethod(dialog, "entityActivated", Qt::DirectConnection,
        Q_ARG(qds::core::EntityId, stock)));
    QCOMPARE(controller->activeViewId(), kDefaultViewId);
    QVERIFY(scene->item(stock));
    QVERIFY(scene->item(stock)->isSelected());
}

QObject *createTestViews()
{
    return new TestViews;
}

#include "TestViews.moc"
