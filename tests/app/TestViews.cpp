#include "CausalAnalysisDialog.h"
#include "DiagramScene.h"
#include "DiagramView.h"
#include "DocumentController.h"
#include "MainWindow.h"

#include <QAction>
#include <QAbstractButton>
#include <QDockWidget>
#include <QGraphicsSceneContextMenuEvent>
#include <QInputDialog>
#include <QLineEdit>
#include <QLineF>
#include <QMenu>
#include <QMessageBox>
#include <QMouseEvent>
#include <QScrollBar>
#include <QSignalSpy>
#include <QTabBar>
#include <QTemporaryDir>
#include <QTimer>
#include <QToolBar>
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
        QAction *action = nullptr;
        for (QAction *candidate : menu->actions()) {
            if (candidate->objectName() == m_name) {
                action = candidate;
                break;
            }
        }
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

class ViewRenameDialogHandler : public QObject
{
public:
    bool eventFilter(QObject *watched, QEvent *event) override
    {
        auto *dialog = qobject_cast<QInputDialog *>(watched);
        if (!dialog || event->type() != QEvent::Show)
            return false;
        QLineEdit *edit = dialog->findChild<QLineEdit *>();
        if (!edit)
            return false;
        edit->setText(QStringLiteral("Renamed"));
        handled = true;
        QTimer::singleShot(0, dialog, &QInputDialog::accept);
        return false;
    }

    bool handled = false;
};

class ViewContextMenuInspector : public QObject
{
public:
    explicit ViewContextMenuInspector(DiagramScene *scene)
        : m_scene(scene)
    {
    }

    bool eventFilter(QObject *watched, QEvent *event) override
    {
        auto *menu = qobject_cast<QMenu *>(watched);
        if (!menu || event->type() != QEvent::Show)
            return false;
        seen = true;
        selection = m_scene->selectedElementIds();
        if (QMenu *copy = menu->findChild<QMenu *>(QStringLiteral("addToViewMenu"))) {
            copyMenuFound = true;
            copyMenuEnabled = copy->isEnabled();
        }
        for (QAction *action : menu->actions()) {
            if (action->objectName() == QStringLiteral("deleteFromModelAction")) {
                deleteActionFound = true;
                deleteActionEnabled = action->isEnabled();
            }
        }
        QTimer::singleShot(0, menu, &QMenu::close);
        return false;
    }

    bool seen = false;
    QVector<EntityId> selection;
    bool copyMenuFound = false;
    bool copyMenuEnabled = false;
    bool deleteActionFound = false;
    bool deleteActionEnabled = false;

private:
    DiagramScene *m_scene;
};

class ViewDeleteConfirmationHandler : public QObject
{
public:
    bool eventFilter(QObject *watched, QEvent *event) override
    {
        auto *dialog = qobject_cast<QMessageBox *>(watched);
        if (!dialog || event->type() != QEvent::Show)
            return false;
        handled = true;
        QTimer::singleShot(0, dialog, [dialog]() { dialog->button(QMessageBox::Yes)->click(); });
        return false;
    }

    bool handled = false;
};

} // namespace

class TestViews : public QObject
{
    Q_OBJECT

private slots:
    void viewCommandsAndUndo();
    void sharedAndPrivateDuplication();
    void globalDeletionAcrossViews();
    void addToViewCommands();
    void mainWindowTabsAndSceneSwitch();
    void viewTabContextActions();
    void tabDoubleClickMaximizesCanvas();
    void deleteViewGuards();
    void duplicateViewCopiesViewport();
    void multiSelectionContextMenu();
    void workspaceRestoresActiveView();
    void analysisActivationFindsProjection();
    void chartCommandsAndUndo();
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

void TestViews::addToViewCommands()
{
    DocumentController controller;
    const EntityId stock = controller.createVariable(ElementKind::Stock, {10.0, 20.0});
    const EntityId auxiliary = controller.createVariable(ElementKind::Variable, {240.0, 20.0});
    const EntityId connector = controller.createConnector(auxiliary, stock);
    const EntityId comment = controller.createComment(QStringLiteral("Private"), {50.0, 100.0});
    const EntityId loop = controller.createLoopIdentifier(LoopKind::Balancing,
        LoopDirection::Clockwise, QStringLiteral("Loop"), {100.0, 150.0});
    Route route = defaultConnectorRoute();
    route.manual = true;
    route.controlPoints[0].relative.y = 90.0;
    controller.setRoute(connector, route);
    const ViewId target = controller.createView(QStringLiteral("Target"));
    const LayerId targetLayer = controller.createLayer(QStringLiteral("Target Layer"));
    QVERIFY(controller.setActiveLayerId(targetLayer));
    QVERIFY(controller.setActiveViewId(kDefaultViewId));
    const quint64 simulationRevision = controller.simulationRevision();
    const quint64 compilationRevision = controller.compilationRevision();
    const int modelCount = std::distance(controller.document().model().elements().begin(),
        controller.document().model().elements().end());

    QVERIFY(controller.addElementsToView(target, {stock, auxiliary, comment, loop}));
    QCOMPARE(controller.activeViewId(), kDefaultViewId);
    const ViewDefinition &targetView = controller.document().view(target);
    QVERIFY(targetView.isProjected(stock));
    QVERIFY(targetView.isProjected(auxiliary));
    QVERIFY(!targetView.isProjected(connector));
    QCOMPARE(targetView.position(stock), Vec2({10.0, 20.0}));
    QCOMPARE(targetView.layerId(stock), targetLayer);
    QCOMPARE(std::distance(controller.document().model().elements().begin(),
        controller.document().model().elements().end()), modelCount);
    QCOMPARE(controller.simulationRevision(), simulationRevision);
    QCOMPARE(controller.compilationRevision(), compilationRevision);

    EntityId copiedComment = 0;
    EntityId copiedLoop = 0;
    for (const DocumentElement *element : targetView.projectedElements()) {
        if (element->kind() == ElementKind::Comment)
            copiedComment = element->id();
        if (element->kind() == ElementKind::LoopIdentifier)
            copiedLoop = element->id();
    }
    QVERIFY(copiedComment != 0 && copiedComment != comment);
    QVERIFY(copiedLoop != 0 && copiedLoop != loop);
    QCOMPARE(static_cast<const Comment *>(controller.document().find(copiedComment))->content(), QStringLiteral("Private"));
    QCOMPARE(static_cast<const LoopIdentifier *>(controller.document().find(copiedLoop))->serial(), 1);

    controller.undoStack().undo();
    QVERIFY(!targetView.isProjected(stock));
    QVERIFY(!targetView.isProjected(connector));
    QVERIFY(controller.document().find(connector));
    QVERIFY(!controller.document().find(copiedComment));
    QVERIFY(!controller.document().find(copiedLoop));
    controller.undoStack().redo();
    QVERIFY(targetView.isProjected(stock));
    QVERIFY(controller.document().find(copiedComment));
    QVERIFY(!targetView.isProjected(connector));
    const int repeatedCopyCommands = controller.undoStack().count();
    QVERIFY(controller.addElementsToView(target, {stock, auxiliary, connector}));
    QVERIFY(targetView.isProjected(connector));
    QCOMPARE(targetView.route(connector), route);
    QCOMPARE(targetView.layerId(connector), targetLayer);
    QCOMPARE(controller.undoStack().count(), repeatedCopyCommands + 1);
    QVERIFY(controller.addElementsToView(target, {stock, auxiliary, connector}));
    QCOMPARE(controller.undoStack().count(), repeatedCopyCommands + 1);

    const EntityId extra = controller.createVariable(ElementKind::Variable, {400.0, 20.0});
    QVERIFY(controller.setActiveViewId(target));
    controller.setLayerState(targetLayer, true, true, true);
    QVERIFY(controller.setActiveViewId(kDefaultViewId));
    const int commandCount = controller.undoStack().count();
    QVERIFY(!controller.addElementsToView(target, {extra}));
    QVERIFY(!targetView.isProjected(extra));
    QCOMPARE(controller.undoStack().count(), commandCount);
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
    window.show();
    QVERIFY(QTest::qWaitForWindowExposed(&window));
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

    QVERIFY(tabs->isMovable());
    QVERIFY(!window.findChild<QAction *>(QStringLiteral("moveViewLeftAction")));
    QVERIFY(!window.findChild<QAction *>(QStringLiteral("moveViewRightAction")));
    const auto dragTab = [tabs](int from, int to) {
        const auto send = [tabs](QEvent::Type type, const QPoint &position, Qt::MouseButton button,
                              Qt::MouseButtons buttons) {
            QMouseEvent event(type, position, tabs->mapToGlobal(position), button, buttons, Qt::NoModifier);
            QApplication::sendEvent(tabs, &event);
            QApplication::processEvents();
        };
        const QPoint source = tabs->tabRect(from).center();
        const QPoint target = tabs->tabRect(to).center();
        send(QEvent::MouseButtonPress, source, Qt::LeftButton, Qt::LeftButton);
        send(QEvent::MouseMove, (source + target) / 2, Qt::NoButton, Qt::LeftButton);
        send(QEvent::MouseMove, target, Qt::NoButton, Qt::LeftButton);
        send(QEvent::MouseButtonRelease, target, Qt::LeftButton, Qt::NoButton);
    };
    dragTab(1, 0);
    QTRY_COMPARE(controller->document().views().front()->id(), copy);
    QCOMPARE(tabs->currentIndex(), 0);
    controller->undoStack().undo();
    QCOMPARE(controller->document().views().back()->id(), copy);
    controller->undoStack().redo();
    QCOMPARE(controller->document().views().front()->id(), copy);
    dragTab(0, 1);
    QTRY_COMPARE(controller->document().views().back()->id(), copy);
    QCOMPARE(tabs->currentIndex(), 1);
    tabs->moveTab(tabs->count() - 1, 0);
    QTRY_COMPARE(tabs->tabData(tabs->count() - 1).toULongLong(), qulonglong(0));
    QCOMPARE(controller->document().views().front()->id(), kDefaultViewId);
    QCOMPARE(controller->document().views().back()->id(), copy);

    ViewRenameDialogHandler renameHandler;
    QApplication::instance()->installEventFilter(&renameHandler);
    contextAction(1, QStringLiteral("renameViewAction"));
    QApplication::instance()->removeEventFilter(&renameHandler);
    QVERIFY(renameHandler.handled);
    QCOMPARE(controller->document().view(copy).name(), QStringLiteral("Renamed"));
    QCOMPARE(tabs->tabText(1), QStringLiteral("Renamed"));

    ViewDeleteConfirmationHandler closeHandler;
    QApplication::instance()->installEventFilter(&closeHandler);
    contextAction(1, QStringLiteral("deleteViewAction"));
    QApplication::instance()->removeEventFilter(&closeHandler);
    QVERIFY(closeHandler.handled);
    QCOMPARE(controller->document().views().size(), 1);
    QCOMPARE(controller->activeViewId(), kDefaultViewId);
}

void TestViews::tabDoubleClickMaximizesCanvas()
{
    MainWindow window;
    window.show();
    QVERIFY(QTest::qWaitForWindowExposed(&window));
    auto *controller = window.findChild<DocumentController *>();
    auto *tabs = window.findChild<QTabBar *>(QStringLiteral("viewTabBar"));
    QVERIFY(controller && tabs);
    QVERIFY(!tabs->tabsClosable());
    const QList<QDockWidget *> docks = window.findChildren<QDockWidget *>();
    const QList<QToolBar *> toolBars = window.findChildren<QToolBar *>();
    QVector<bool> dockVisibility;
    QVector<bool> toolBarVisibility;
    for (QDockWidget *dock : docks)
        dockVisibility.push_back(dock->isVisible());
    for (QToolBar *toolBar : toolBars)
        toolBarVisibility.push_back(toolBar->isVisible());
    const int commandCount = controller->undoStack().count();
    const quint64 compilationRevision = controller->compilationRevision();
    const QString viewName = controller->document().view(controller->activeViewId()).name();

    QVERIFY(QMetaObject::invokeMethod(tabs, "tabBarDoubleClicked", Qt::DirectConnection,
        Q_ARG(int, tabs->currentIndex())));
    QApplication::processEvents();
    for (QDockWidget *dock : docks)
        QVERIFY(!dock->isVisible());
    for (QToolBar *toolBar : toolBars)
        QVERIFY(!toolBar->isVisible());
    QVERIFY(tabs->isVisible());
    QVERIFY(!QApplication::activeModalWidget());

    QVERIFY(QMetaObject::invokeMethod(tabs, "tabBarDoubleClicked", Qt::DirectConnection, Q_ARG(int, -1)));
    QVERIFY(QMetaObject::invokeMethod(tabs, "tabBarDoubleClicked", Qt::DirectConnection,
        Q_ARG(int, tabs->count() - 1)));
    for (QDockWidget *dock : docks)
        QVERIFY(!dock->isVisible());
    for (QToolBar *toolBar : toolBars)
        QVERIFY(!toolBar->isVisible());

    QVERIFY(QMetaObject::invokeMethod(tabs, "tabBarDoubleClicked", Qt::DirectConnection,
        Q_ARG(int, tabs->currentIndex())));
    QApplication::processEvents();
    for (int index = 0; index < docks.size(); ++index)
        QCOMPARE(docks[index]->isVisible(), dockVisibility[index]);
    for (int index = 0; index < toolBars.size(); ++index)
        QCOMPARE(toolBars[index]->isVisible(), toolBarVisibility[index]);
    QCOMPARE(controller->document().view(controller->activeViewId()).name(), viewName);
    QCOMPARE(controller->undoStack().count(), commandCount);
    QCOMPARE(controller->compilationRevision(), compilationRevision);
}

void TestViews::deleteViewGuards()
{
    MainWindow window;
    auto *controller = window.findChild<DocumentController *>();
    auto *tabs = window.findChild<QTabBar *>(QStringLiteral("viewTabBar"));
    auto *close = window.findChild<QAction *>(QStringLiteral("deleteViewAction"));
    QVERIFY(controller && tabs && close);
    QVERIFY(window.findChild<QMenu *>(QStringLiteral("addToViewMenu")));
    QVERIFY(window.findChild<QAction *>(QStringLiteral("deleteFromModelAction")));
    QVERIFY(!tabs->tabsClosable());
    QVERIFY(!close->isEnabled());

    controller->createVariable(ElementKind::Stock, {10.0, 20.0});
    const ViewId copy = controller->duplicateView(kDefaultViewId);
    QVERIFY(copy != 0);
    QVERIFY(close->isEnabled());
    const int commandCount = controller->undoStack().count();
    QTimer::singleShot(0, &window, [this]() {
        auto *dialog = qobject_cast<QMessageBox *>(QApplication::activeModalWidget());
        QVERIFY(dialog);
        dialog->button(QMessageBox::No)->click();
    });
    close->trigger();
    QCOMPARE(controller->document().views().size(), 2);
    QCOMPARE(controller->undoStack().count(), commandCount);

    QTimer::singleShot(0, &window, [this]() {
        auto *dialog = qobject_cast<QMessageBox *>(QApplication::activeModalWidget());
        QVERIFY(dialog);
        dialog->button(QMessageBox::Yes)->click();
    });
    close->trigger();
    QCOMPARE(controller->document().views().size(), 1);
    QVERIFY(!close->isEnabled());
    controller->undoStack().undo();
    QCOMPARE(controller->document().views().size(), 2);
    QVERIFY(close->isEnabled());
}

void TestViews::duplicateViewCopiesViewport()
{
    MainWindow window;
    window.show();
    QVERIFY(QTest::qWaitForWindowExposed(&window));
    auto *controller = window.findChild<DocumentController *>();
    auto *scene = window.findChild<DiagramScene *>();
    auto *view = window.findChild<DiagramView *>();
    QVERIFY(controller && scene && view);
    const EntityId stock = controller->createVariable(ElementKind::Stock, {50.0, 80.0});
    scene->item(stock)->setSelected(true);
    view->setZoomFactor(1.35);
    view->centerOn(QPointF(240.0, 320.0));
    QApplication::processEvents();
    const QPointF center = view->mapToScene(view->viewport()->rect().center());
    const int scrollX = view->horizontalScrollBar()->value();
    const int scrollY = view->verticalScrollBar()->value();

    const ViewId copy = controller->duplicateView(kDefaultViewId);
    QVERIFY(copy != 0);
    QCOMPARE(controller->activeViewId(), copy);
    QCOMPARE(view->zoomFactor(), 1.35);
    const QPointF copiedCenter = view->mapToScene(view->viewport()->rect().center());
    QVERIFY2(QLineF(center, copiedCenter).length() < 4.0,
        qPrintable(QStringLiteral("source=%1,%2 copy=%3,%4").arg(center.x()).arg(center.y())
            .arg(copiedCenter.x()).arg(copiedCenter.y())));
    QVERIFY(qAbs(view->horizontalScrollBar()->value() - scrollX) <= 1);
    QVERIFY(qAbs(view->verticalScrollBar()->value() - scrollY) <= 1);
    QVERIFY(scene->selectedElementIds().isEmpty());
}

void TestViews::multiSelectionContextMenu()
{
    DocumentController controller;
    const ViewId target = controller.createView(QStringLiteral("Target"));
    QVERIFY(target != 0);
    QVERIFY(controller.setActiveViewId(kDefaultViewId));
    DiagramScene scene(&controller);
    const EntityId first = controller.createVariable(ElementKind::Variable, {0.0, 0.0});
    const EntityId second = controller.createVariable(ElementKind::Variable, {150.0, 0.0});
    const EntityId third = controller.createVariable(ElementKind::Variable, {300.0, 0.0});
    scene.item(first)->setSelected(true);
    scene.item(second)->setSelected(true);

    const auto openMenu = [&scene](EntityId id, ViewContextMenuInspector &inspector) {
        QApplication::instance()->installEventFilter(&inspector);
        QGraphicsSceneContextMenuEvent event(QEvent::GraphicsSceneContextMenu);
        event.setReason(QGraphicsSceneContextMenuEvent::Mouse);
        event.setScenePos(scene.item(id)->center());
        event.setScreenPos(QPoint(20, 20));
        QApplication::sendEvent(&scene, &event);
        QApplication::instance()->removeEventFilter(&inspector);
    };

    ViewContextMenuInspector inspector(&scene);
    openMenu(first, inspector);
    QVERIFY(inspector.seen);
    const QSet<EntityId> actualSelection(inspector.selection.begin(), inspector.selection.end());
    const QSet<EntityId> expectedSelection {first, second};
    QCOMPARE(actualSelection, expectedSelection);
    QVERIFY(inspector.copyMenuFound);
    QVERIFY(inspector.copyMenuEnabled);
    QVERIFY(inspector.deleteActionFound);
    QVERIFY(inspector.deleteActionEnabled);
    const QVector<EntityId> remainingIds = scene.selectedElementIds();
    const QSet<EntityId> remainingSelection(remainingIds.begin(), remainingIds.end());
    QCOMPARE(remainingSelection, expectedSelection);

    ViewContextMenuInspector replacement(&scene);
    openMenu(third, replacement);
    QVERIFY(replacement.seen);
    QCOMPARE(replacement.selection, (QVector<EntityId> {third}));
    QCOMPARE(scene.selectedElementIds(), (QVector<EntityId> {third}));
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

void TestViews::chartCommandsAndUndo()
{
    DocumentController controller;
    const EntityId stock = controller.createVariable(ElementKind::Stock, {0.0, 0.0});
    QVERIFY(controller.renameElement(stock, QStringLiteral("Population")));
    ChartDefinition::Data data;
    data.variableNameKey = QStringLiteral("population");
    data.title = QStringLiteral("History");
    const EntityId chart = controller.createChart(data, {300.0, 200.0});
    QVERIFY(chart != 0);
    controller.undoStack().undo();
    QVERIFY(!controller.document().find(chart));
    controller.undoStack().redo();
    QVERIFY(controller.document().find(chart));

    ChartDefinition::Data resized = data;
    resized.width = 640.0;
    QVERIFY(controller.setChart(chart, resized));
    QCOMPARE(static_cast<const ChartDefinition *>(controller.document().find(chart))->data(), resized);
    controller.undoStack().undo();
    QCOMPARE(static_cast<const ChartDefinition *>(controller.document().find(chart))->data(), data);
    controller.undoStack().redo();

    QVERIFY(controller.renameElement(stock, QStringLiteral("Rabbit Population")));
    QCOMPARE(static_cast<const ChartDefinition *>(controller.document().find(chart))->data().variableNameKey,
        QStringLiteral("rabbit_population"));
    controller.undoStack().undo();
    QCOMPARE(static_cast<const ChartDefinition *>(controller.document().find(chart))->data().variableNameKey,
        QStringLiteral("population"));
    controller.undoStack().redo();

    const LayerId overlay = controller.createLayer(QStringLiteral("Overlay"));
    QVERIFY(overlay != 0);
    const EntityId layeredCopy = controller.copyChartToLayer(chart, overlay);
    QVERIFY(layeredCopy != 0 && layeredCopy != chart);
    QCOMPARE(controller.document().view(kDefaultViewId).layerId(layeredCopy), overlay);
    QCOMPARE(static_cast<const ChartDefinition *>(controller.document().find(layeredCopy))->data(),
        static_cast<const ChartDefinition *>(controller.document().find(chart))->data());
    const Vec2 copiedPosition = controller.document().view(kDefaultViewId).position(layeredCopy);
    QCOMPARE(copiedPosition, Vec2({324.0, 224.0}));
    controller.undoStack().undo();
    QVERIFY(!controller.document().find(layeredCopy));
    controller.undoStack().redo();
    QVERIFY(controller.document().find(layeredCopy));
    QVERIFY(controller.setLayerState(overlay, true, true, true));
    QVERIFY(!controller.copyChartToLayer(chart, overlay));
    QVERIFY(controller.setLayerState(overlay, false, true, false));
    QVERIFY(!controller.copyChartToLayer(chart, overlay));
    QVERIFY(controller.setLayerState(overlay, true, true, false));

    const quint64 simulationRevision = controller.simulationRevision();
    const ClipboardData clipboard = controller.copyElements({chart});
    const QVector<EntityId> pasted = controller.pasteClipboard(clipboard, {50.0, 60.0});
    QCOMPARE(pasted.size(), 1);
    QVERIFY(pasted.front() != chart);
    QCOMPARE(static_cast<const ChartDefinition *>(controller.document().find(pasted.front()))->data().title,
        QStringLiteral("History"));
    controller.removeElements({pasted.front()});
    QVERIFY(!controller.document().find(pasted.front()));
    controller.undoStack().undo();
    QVERIFY(controller.document().find(pasted.front()));
    QCOMPARE(controller.simulationRevision(), simulationRevision);
}

QObject *createTestViews()
{
    return new TestViews;
}

#include "TestViews.moc"
