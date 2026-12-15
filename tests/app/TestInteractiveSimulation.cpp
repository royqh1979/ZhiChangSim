#include "DiagramItems.h"
#include "DiagramPalette.h"
#include "DiagramScene.h"
#include "DiagramView.h"
#include "DocumentController.h"
#include "MainWindow.h"
#include "SimulationController.h"
#include "ModelParameterSlider.h"

#include <QAction>
#include <QApplication>
#include <QDialog>
#include <QDoubleValidator>
#include <QGraphicsProxyWidget>
#include <QImage>
#include <QLabel>
#include <QLineEdit>
#include <QPainter>
#include <QSpinBox>
#include <QStyleOptionGraphicsItem>
#include <QTableWidget>
#include <QTabWidget>
#include <QToolBar>
#include <QToolButton>
#include <QtTest>

using namespace qds::core;

namespace {

struct ModelIds {
    EntityId stock = 0;
    EntityId flow = 0;
    EntityId rate = 0;
};

ModelIds createModel(MainWindow &window)
{
    auto *document = window.findChild<DocumentController *>();
    ModelIds ids;
    ids.stock = document->createVariable(ElementKind::Stock, QPointF(0.0, 0.0));
    const EntityId cloud = document->createCloud(QPointF(-150.0, 0.0));
    ids.flow = document->createFlow(cloud, ids.stock);
    ids.rate = document->createVariable(ElementKind::Variable, QPointF(0.0, -150.0));
    document->renameElement(ids.stock, "stock");
    document->renameElement(ids.flow, "growth");
    document->renameElement(ids.rate, "rate");
    document->setInitialEquation(ids.stock, "1");
    document->setEquation(ids.flow, "stock * rate");
    document->setEquation(ids.rate, "1");
    if (!document->setModelParameter(ids.rate, true))
        return {};
    document->setSimulationSettings({0.0, 2.0, 1.0, 1.0});
    return ids;
}

QLineEdit *interactiveValueEditor(DiagramScene *scene)
{
    for (QGraphicsItem *item : scene->items()) {
        auto *proxy = qgraphicsitem_cast<QGraphicsProxyWidget *>(item);
        QWidget *widget = proxy ? proxy->widget() : nullptr;
        auto *editor = widget ? widget->findChild<QLineEdit *>(QStringLiteral("interactiveValueEditor")) : nullptr;
        if (editor)
            return editor;
    }
    return nullptr;
}

void sendViewMouseMove(DiagramView &view, const QPoint &position)
{
    QMouseEvent event(QEvent::MouseMove, position, view.viewport()->mapToGlobal(position),
        Qt::NoButton, Qt::NoButton, Qt::NoModifier);
    QApplication::sendEvent(view.viewport(), &event);
}

ModelParameterSlider *activeSlider(DiagramScene *scene)
{
    for (QWidget *widget : QApplication::allWidgets()) {
        auto *slider = qobject_cast<ModelParameterSlider *>(widget);
        QGraphicsProxyWidget *proxy = slider ? slider->graphicsProxyWidget() : nullptr;
        if (slider && proxy && proxy->scene() == scene && slider->isVisible())
            return slider;
    }
    return nullptr;
}

QToolButton *resultHoldButton(QTableWidget *table, EntityId id)
{
    for (int row = 0; row < table->rowCount(); ++row) {
        if (table->item(row, 0)->data(Qt::UserRole).toULongLong() == id)
            return qobject_cast<QToolButton *>(table->cellWidget(row, 3));
    }
    return nullptr;
}

int colorPixelCount(QGraphicsItem &item, const QColor &color, QRectF region = {})
{
    const QRectF bounds = region.isNull() ? item.boundingRect() : region;
    QImage image(qMax(1, qCeil(bounds.width() * 2.0)), qMax(1, qCeil(bounds.height() * 2.0)),
        QImage::Format_ARGB32);
    image.fill(Qt::white);
    QPainter painter(&image);
    painter.scale(2.0, 2.0);
    painter.translate(-bounds.topLeft());
    QStyleOptionGraphicsItem option;
    item.paint(&painter, &option, nullptr);
    painter.end();
    int count = 0;
    for (int y = 0; y < image.height(); ++y) {
        for (int x = 0; x < image.width(); ++x)
            count += image.pixelColor(x, y) == color ? 1 : 0;
    }
    return count;
}

class TestInteractiveSimulationUi : public QObject
{
    Q_OBJECT

private slots:
    void sessionToolbarCanvasAndResults();
    void interactivePagesVisibility();
    void allScalarElementsAcceptCurrentValues();
    void selectedExternalTextUsesSelectionColor();
    void holdFromCanvasAndResults();
    void canvasTextboxCommitAndCancel();
    void automaticResultsForRunsAndLive();
    void wfinvStepBoundary();
};

void TestInteractiveSimulationUi::sessionToolbarCanvasAndResults()
{
    MainWindow window;
    window.resize(1000, 700);
    window.show();
    auto *documents = window.findChild<DocumentController *>();
    auto *simulation = window.findChild<SimulationController *>();
    auto *scene = window.findChild<DiagramScene *>();
    const ModelIds ids = createModel(window);
    auto *action = window.findChild<QAction *>("interactiveSimulationAction");
    auto *toolBar = window.findChild<QToolBar *>("interactiveSimulationToolBar");
    QVERIFY(action && toolBar);
    QVERIFY(!toolBar->isVisible());
    auto *stockItem = dynamic_cast<VariableItem *>(scene->item(ids.stock));
    auto *flowItem = dynamic_cast<FlowItem *>(scene->item(ids.flow));
    auto *rateItem = dynamic_cast<VariableItem *>(scene->item(ids.rate));
    QVERIFY(stockItem && flowItem && rateItem);
    const QRectF stockLabel = stockItem->labelRect();
    const QRectF flowLabel = flowItem->labelRect();
    const QRectF rateLabel = rateItem->labelRect();
    QVERIFY(colorPixelCount(*rateItem, diagram_palette::ModelParameterColor) > 0);
    const QByteArray savedLayout = window.saveState();
    window.restoreState(savedLayout);
    action->trigger();
    QTRY_VERIFY(simulation->interactiveSimulationEnabled());
    QTRY_VERIFY(toolBar->isVisible());
    QTRY_VERIFY(toolBar->width() >= toolBar->sizeHint().width());
    QVERIFY(!toolBar->isFloating());
    QCOMPARE(window.toolBarArea(toolBar), Qt::TopToolBarArea);
    QVERIFY(!action->icon().isNull());
    auto *forwardEnd = window.findChild<QAction *>("interactiveForwardEndAction");
    QVERIFY(forwardEnd && !forwardEnd->icon().isNull());
    QVERIFY(forwardEnd->icon().cacheKey() != window.findChild<QAction *>("runAction")->icon().cacheKey());
    const QList<QAction *> toolBarActions = toolBar->actions();
    int stepsAction = -1;
    for (int index = 0; index < toolBarActions.size(); ++index) {
        if (toolBar->widgetForAction(toolBarActions[index]) == window.findChild<QSpinBox *>("interactiveStepCount"))
            stepsAction = index;
    }
    QCOMPARE(toolBarActions.indexOf(window.findChild<QAction *>("interactiveBackwardAction")) + 1,
        toolBarActions.indexOf(window.findChild<QAction *>("interactiveForwardAction")));
    QCOMPARE(toolBarActions.indexOf(window.findChild<QAction *>("interactiveForwardAction")) + 1, stepsAction);
    QCOMPARE(stepsAction + 1, toolBarActions.indexOf(forwardEnd));
    QCOMPARE(stockItem->labelRect(), stockLabel);
    QCOMPARE(flowItem->labelRect(), flowLabel);
    QCOMPARE(rateItem->labelRect(), rateLabel);
    QCOMPARE(rateItem->currentDisplayValue(), std::optional<double>(1.0));
    QCOMPARE(colorPixelCount(*rateItem, diagram_palette::ModelParameterColor), 0);
    QVERIFY(colorPixelCount(*rateItem, diagram_palette::EntityTextColor) > 0);
    QVERIFY(stockItem && flowItem);
    QCOMPARE(stockItem->currentDisplayValue(), std::optional<double>(1.0));
    QCOMPARE(flowItem->simulationValue(), std::optional<double>(1.0));
    scene->clearSelection();
    rateItem->setSelected(true);
    QVERIFY(!activeSlider(scene));
    scene->clearSelection();
    QCOMPARE(window.findChild<QLabel *>("interactiveCurrentStep")->text(), QStringLiteral("0 / 2"));
    QVERIFY(simulation->runEntries().isEmpty());
    auto *tabs = window.findChild<QTabWidget *>("resultsTabs");
    auto *results = window.findChild<QTableWidget *>("interactiveResultsTable");
    auto *history = window.findChild<QTableWidget *>("interactiveEditHistoryTable");
    QVERIFY(tabs && results && history);
    QVERIFY(tabs->indexOf(results) >= 0);
    QVERIFY(tabs->indexOf(history) >= 0);
    QVERIFY(!simulation->start("blocked"));
    QVERIFY(!simulation->setLiveSimulationEnabled(true));

    window.findChild<QAction *>("interactiveForwardAction")->trigger();
    QCOMPARE(simulation->interactiveCurrentStep(), quint64(1));
    QCOMPARE(stockItem->currentDisplayValue(), std::optional<double>(2.0));
    QVERIFY(!simulation->setInteractiveCurrentValue(ids.stock, 10.0));
    QCOMPARE(stockItem->currentDisplayValue(), std::optional<double>(10.0));
    QCOMPARE(simulation->interactiveEditLog().size(), 1);
    window.findChild<QAction *>("interactiveForwardAction")->trigger();
    QCOMPARE(stockItem->currentDisplayValue(), std::optional<double>(20.0));
    window.findChild<QAction *>("interactiveBackwardAction")->trigger();
    QCOMPARE(stockItem->currentDisplayValue(), std::optional<double>(10.0));
    action->trigger();
    QTRY_VERIFY(!simulation->interactiveSimulationEnabled());
    QTRY_VERIFY(!toolBar->isVisible());
    QVERIFY(!stockItem->currentDisplayValue());
    QVERIFY(!tabs->isTabVisible(tabs->indexOf(results)));
    QVERIFY(!tabs->isTabVisible(tabs->indexOf(history)));
    QVERIFY(!results->isVisible());
    QVERIFY(!history->isVisible());

    action->trigger();
    QVERIFY(!simulation->setInteractiveCurrentValue(ids.stock, 5.0));
    window.findChild<QAction *>("interactiveForwardEndAction")->trigger();
    QCOMPARE(simulation->interactiveCurrentStep(), quint64(2));
    window.findChild<QAction *>("snapshotAction")->trigger();
    QCOMPARE(simulation->runEntries().size(), 1);
    QCOMPARE(simulation->runEntries().front().displayName, QStringLiteral("Snapshot1"));
    QCOMPARE(simulation->runEntries().front().run->interactiveEditLog().size(), 1);
    QVERIFY(simulation->interactiveBranchSnapshotted());
    QVERIFY(!simulation->setInteractiveCurrentValue(ids.stock, 21.0));
    QVERIFY(!simulation->interactiveBranchSnapshotted());
    QCOMPARE(simulation->interactiveEditLog().size(), 2);
    QVERIFY(!simulation->setInteractiveCurrentValue(ids.stock, 20.0));
    QVERIFY(simulation->interactiveBranchSnapshotted());
    QCOMPARE(simulation->interactiveEditLog().size(), 1);

    simulation->rewindInteractive(2);
    QVERIFY(!simulation->setInteractiveCurrentValue(ids.stock, 1.0));
    window.findChild<QAction *>("interactiveForwardEndAction")->trigger();
    QVERIFY(!simulation->setInteractiveCurrentValue(ids.stock, 20.0));
    QCOMPARE(simulation->interactiveCurrentValue(ids.stock), std::optional<double>(20.0));
    QVERIFY(!simulation->interactiveBranchSnapshotted());
    window.findChild<QAction *>("snapshotAction")->trigger();
    QVERIFY(simulation->interactiveBranchSnapshotted());
    QCOMPARE(simulation->runEntries().size(), 2);
    action->trigger();
    QTRY_VERIFY(!simulation->interactiveSimulationEnabled());
}

void TestInteractiveSimulationUi::interactivePagesVisibility()
{
    MainWindow window;
    window.show();
    createModel(window);
    auto *simulation = window.findChild<SimulationController *>();
    auto *dialog = window.findChild<QDialog *>("runResultsDialog");
    auto *tabs = window.findChild<QTabWidget *>("resultsTabs");
    auto *results = window.findChild<QTableWidget *>("interactiveResultsTable");
    auto *history = window.findChild<QTableWidget *>("interactiveEditHistoryTable");
    QVERIFY(simulation && dialog && tabs && results && history);
    dialog->show();
    QVERIFY(QTest::qWaitForWindowExposed(dialog));

    QVERIFY(!results->isVisible());
    QVERIFY(!history->isVisible());
    const int resultsIndex = tabs->indexOf(results);
    const int historyIndex = tabs->indexOf(history);
    QVERIFY(resultsIndex >= 0);
    QVERIFY(historyIndex >= 0);
    QVERIFY(!tabs->isTabVisible(resultsIndex));
    QVERIFY(!tabs->isTabVisible(historyIndex));

    window.findChild<QAction *>("interactiveSimulationAction")->trigger();
    QTRY_VERIFY(simulation->interactiveSimulationEnabled());
    QVERIFY(tabs->isTabVisible(resultsIndex));
    QVERIFY(tabs->isTabVisible(historyIndex));
    tabs->setCurrentWidget(results);
    QTRY_VERIFY(results->isVisible());
    tabs->setCurrentWidget(history);
    QTRY_VERIFY(history->isVisible());

    window.findChild<QAction *>("interactiveSimulationAction")->trigger();
    QTRY_VERIFY(!simulation->interactiveSimulationEnabled());
    QVERIFY(!tabs->isTabVisible(resultsIndex));
    QVERIFY(!tabs->isTabVisible(historyIndex));
    QVERIFY(!results->isVisible());
    QVERIFY(!history->isVisible());
    dialog->close();
    dialog->show();
    QVERIFY(QTest::qWaitForWindowExposed(dialog));
    QVERIFY(!results->isVisible());
    QVERIFY(!history->isVisible());
}

void TestInteractiveSimulationUi::allScalarElementsAcceptCurrentValues()
{
    MainWindow window;
    const ModelIds ids = createModel(window);
    auto *documents = window.findChild<DocumentController *>();
    auto *simulation = window.findChild<SimulationController *>();
    const quint64 definitionRevision = documents->definitionRevision();
    window.findChild<QAction *>("interactiveSimulationAction")->trigger();
    QTRY_VERIFY(simulation->interactiveSimulationEnabled());
    const QVector<QPair<EntityId, double>> edits {{ids.stock, 10.0}, {ids.rate, 3.0}, {ids.flow, 4.0}};
    for (const auto &edit : edits)
        QVERIFY(!simulation->setInteractiveCurrentValue(edit.first, edit.second));
    QCOMPARE(simulation->interactiveEditLog().size(), 3);
    auto *results = window.findChild<QTableWidget *>("interactiveResultsTable");
    QVERIFY(results);
    for (int row = 0; row < results->rowCount(); ++row)
        QVERIFY(results->item(row, 2)->flags() & Qt::ItemIsEditable);
    QCOMPARE(documents->definitionRevision(), definitionRevision);
}

void TestInteractiveSimulationUi::selectedExternalTextUsesSelectionColor()
{
    MainWindow window;
    auto *documents = window.findChild<DocumentController *>();
    auto *simulation = window.findChild<SimulationController *>();
    auto *scene = window.findChild<DiagramScene *>();
    const ModelIds ids = createModel(window);
    const EntityId plain = documents->createVariable(ElementKind::Variable, QPointF(200.0, -150.0));
    documents->renameElement(plain, "plain");
    documents->setEquation(plain, "2");
    window.findChild<QAction *>("interactiveSimulationAction")->trigger();
    QTRY_VERIFY(simulation->interactiveSimulationEnabled());

    auto *flow = dynamic_cast<FlowItem *>(scene->item(ids.flow));
    auto *plainItem = dynamic_cast<VariableItem *>(scene->item(plain));
    auto *stock = dynamic_cast<VariableItem *>(scene->item(ids.stock));
    QVERIFY(flow && plainItem && stock);
    const QRectF flowText = flow->labelRect().united(flow->valueRect());
    QVERIFY(colorPixelCount(*flow, diagram_palette::EntityTextColor, flowText) > 0);
    flow->setSelected(true);
    QVERIFY(colorPixelCount(*flow, diagram_palette::SelectionColor, flowText) > 0);
    QCOMPARE(colorPixelCount(*flow, diagram_palette::EntityTextColor, flowText), 0);

    flow->setSelected(false);
    plainItem->setSelected(true);
    QVERIFY(colorPixelCount(*plainItem, diagram_palette::SelectionColor, plainItem->valueRect()) > 0);
    QCOMPARE(colorPixelCount(*plainItem, diagram_palette::EntityTextColor, plainItem->valueRect()), 0);
    const QRectF plainLabel = plainItem->labelRect().adjusted(0.0, 3.0, 0.0, -3.0);
    QVERIFY(colorPixelCount(*plainItem, diagram_palette::EntityTextColor, plainLabel) > 0);
    QCOMPARE(colorPixelCount(*plainItem, diagram_palette::SelectionColor, plainLabel), 0);

    plainItem->setSelected(false);
    stock->setSelected(true);
    const QRectF stockLabel = stock->labelRect().adjusted(0.0, 3.0, 0.0, -3.0);
    QVERIFY(colorPixelCount(*stock, diagram_palette::EntityTextColor, stockLabel) > 0);
    QCOMPARE(colorPixelCount(*stock, diagram_palette::SelectionColor, stockLabel), 0);
    QVERIFY(colorPixelCount(*stock, diagram_palette::SelectionColor, stock->valueRect()) > 0);
    QCOMPARE(colorPixelCount(*stock, diagram_palette::EntityTextColor, stock->valueRect()), 0);

    stock->setSelected(false);
    auto *parameter = dynamic_cast<VariableItem *>(scene->item(ids.rate));
    QVERIFY(parameter);
    parameter->setSelected(true);
    const QRectF parameterText = parameter->labelRect().united(parameter->valueRect())
        .adjusted(0.0, 3.0, 0.0, -3.0);
    QVERIFY(colorPixelCount(*parameter, diagram_palette::EntityTextColor, parameterText) > 0);
    QCOMPARE(colorPixelCount(*parameter, diagram_palette::SelectionColor, parameterText), 0);
}

void TestInteractiveSimulationUi::holdFromCanvasAndResults()
{
    MainWindow window;
    window.resize(1000, 700);
    window.show();
    QVERIFY(QTest::qWaitForWindowExposed(&window));
    auto *simulation = window.findChild<SimulationController *>();
    auto *scene = window.findChild<DiagramScene *>();
    auto *view = window.findChild<DiagramView *>();
    const ModelIds ids = createModel(window);
    window.findChild<QAction *>("interactiveSimulationAction")->trigger();
    QTRY_VERIFY(simulation->interactiveSimulationEnabled());
    window.findChild<QDialog *>("runResultsDialog")->show();
    QApplication::processEvents();
    auto *results = window.findChild<QTableWidget *>("interactiveResultsTable");
    auto *history = window.findChild<QTableWidget *>("interactiveEditHistoryTable");
    auto *stock = dynamic_cast<VariableItem *>(scene->item(ids.stock));
    QVERIFY(results && history && stock);
    view->centerOn(stock);
    QApplication::processEvents();
    const QPoint point = view->mapFromScene(stock->mapToScene(stock->valueRect().center()));
    QTest::mouseClick(view->viewport(), Qt::LeftButton, Qt::NoModifier, point);
    QTest::mouseClick(view->viewport(), Qt::LeftButton, Qt::NoModifier, point);
    QTRY_VERIFY(interactiveValueEditor(scene));
    auto *editor = interactiveValueEditor(scene);
    auto *hold = editor->parentWidget()->findChild<QToolButton *>("interactiveHoldButton");
    QVERIFY(hold);
    QCOMPARE(hold->cursor().shape(), Qt::PointingHandCursor);
    QVERIFY(!hold->isChecked());
    QTest::mouseClick(hold, Qt::LeftButton);
    QTRY_VERIFY(simulation->isInteractiveCurrentValueHeld(ids.stock));
    QTRY_VERIFY(stock->valueHeld());
    QVERIFY(colorPixelCount(*stock, diagram_palette::SelectionColor, stock->heldMarkerRect()) > 0);
    QCOMPARE(simulation->interactiveEditLog().size(), 1);
    QVERIFY(simulation->interactiveEditLog().front().newHeld);
    QTRY_COMPARE(history->item(0, 3)->text(), QStringLiteral("Hold"));
    QToolButton *resultHold = resultHoldButton(results, ids.stock);
    QVERIFY(resultHold && resultHold->isChecked());

    QTest::mouseClick(resultHold, Qt::LeftButton);
    QTRY_VERIFY(!simulation->isInteractiveCurrentValueHeld(ids.stock));
    QTRY_VERIFY(!stock->valueHeld());
    QCOMPARE(colorPixelCount(*stock, diagram_palette::SelectionColor, stock->heldMarkerRect()), 0);
    QVERIFY(simulation->interactiveEditLog().isEmpty());
    QCOMPARE(history->rowCount(), 0);

    QTest::mouseClick(view->viewport(), Qt::LeftButton, Qt::NoModifier, point);
    QTRY_VERIFY(interactiveValueEditor(scene));
    editor = interactiveValueEditor(scene);
    QTest::keyClicks(editor, QStringLiteral("10"));
    hold = editor->parentWidget()->findChild<QToolButton *>("interactiveHoldButton");
    QTest::mouseClick(hold, Qt::LeftButton);
    QTRY_VERIFY(simulation->isInteractiveCurrentValueHeld(ids.stock));
    QCOMPARE(simulation->interactiveCurrentValue(ids.stock), std::optional<double>(10.0));
    QCOMPARE(simulation->interactiveEditLog().size(), 1);
    QCOMPARE(simulation->interactiveEditLog().front().previousValue, 1.0);
    QCOMPARE(simulation->interactiveEditLog().front().newValue, 10.0);
    QVERIFY(simulation->interactiveEditLog().front().newHeld);
    QTRY_COMPARE(history->item(0, 3)->text(), QStringLiteral("Set + Hold"));
    resultHold = resultHoldButton(results, ids.stock);
    QVERIFY(resultHold && resultHold->isChecked());

    QTest::mouseClick(resultHold, Qt::LeftButton);
    QTRY_VERIFY(!simulation->isInteractiveCurrentValueHeld(ids.stock));
    QCOMPARE(simulation->interactiveEditLog().size(), 1);
    QVERIFY(!simulation->interactiveEditLog().front().newHeld);
    QTRY_COMPARE(history->item(0, 3)->text(), QStringLiteral("Set"));
    window.findChild<QAction *>("interactiveForwardAction")->trigger();
    QCOMPARE(simulation->interactiveCurrentValue(ids.stock), std::optional<double>(20.0));
}

void TestInteractiveSimulationUi::canvasTextboxCommitAndCancel()
{
    MainWindow window;
    window.resize(1000, 700);
    window.show();
    QVERIFY(QTest::qWaitForWindowExposed(&window));
    auto *documents = window.findChild<DocumentController *>();
    auto *simulation = window.findChild<SimulationController *>();
    auto *scene = window.findChild<DiagramScene *>();
    auto *view = window.findChild<DiagramView *>();
    const ModelIds ids = createModel(window);
    window.findChild<QAction *>("interactiveSimulationAction")->trigger();
    auto *item = dynamic_cast<VariableItem *>(scene->item(ids.stock));
    view->centerOn(item);
    QApplication::processEvents();
    const QPoint point = view->mapFromScene(item->mapToScene(item->valueRect().center()));
    sendViewMouseMove(*view, point);
    QTRY_COMPARE(view->viewport()->cursor().shape(), Qt::OpenHandCursor);
    QTest::mouseClick(view->viewport(), Qt::LeftButton, Qt::NoModifier, point);
    QVERIFY(item->isSelected());
    QVERIFY(!interactiveValueEditor(scene));
    sendViewMouseMove(*view, point);
    QTRY_COMPARE(view->viewport()->cursor().shape(), Qt::PointingHandCursor);
    QTest::mouseClick(view->viewport(), Qt::LeftButton, Qt::NoModifier, point);
    QTRY_VERIFY(interactiveValueEditor(scene));
    auto *editor = interactiveValueEditor(scene);
    QCOMPARE(editor->cursor().shape(), Qt::IBeamCursor);
    QVERIFY(qobject_cast<const QDoubleValidator *>(editor->validator()));
    QTest::keyClick(editor, 'x');
    QCOMPARE(editor->text(), QStringLiteral("1"));
    QTest::keyClick(editor, '1');
    QTest::keyClick(editor, '0');
    QTest::keyClick(editor, 'x');
    QCOMPARE(editor->text(), QStringLiteral("10"));
    QTest::keyClick(editor, Qt::Key_Return);
    QCOMPARE(simulation->interactiveCurrentValue(ids.stock), std::optional<double>(10.0));
    QCOMPARE(simulation->interactiveEditLog().size(), 1);
    QCOMPARE(static_cast<const Stock *>(documents->document().findByName("stock"))->initialEquation(), QStringLiteral("1"));

    QTest::mouseClick(view->viewport(), Qt::LeftButton, Qt::NoModifier, point);
    QTRY_VERIFY(interactiveValueEditor(scene));
    editor = interactiveValueEditor(scene);
    QVERIFY(editor->hasFocus());
    QTest::keyClick(editor, '1');
    QTest::keyClick(editor, '2');
    QTest::keyClick(editor, '3');
    QCOMPARE(editor->text(), QStringLiteral("123"));
    QApplication::processEvents();
    QKeyEvent cancelEvent(QEvent::KeyPress, Qt::Key_Escape, Qt::NoModifier);
    QApplication::sendEvent(editor, &cancelEvent);
    QVERIFY(!interactiveValueEditor(scene));
    QCOMPARE(simulation->interactiveCurrentValue(ids.stock), std::optional<double>(10.0));
    QCOMPARE(simulation->interactiveEditLog().size(), 1);

    QTest::mouseClick(view->viewport(), Qt::LeftButton, Qt::NoModifier, point);
    QTRY_VERIFY(interactiveValueEditor(scene));
    editor = interactiveValueEditor(scene);
    QTest::keyClicks(editor, QStringLiteral("-1.5e2"));
    QCOMPARE(editor->text(), QStringLiteral("-1.5e2"));
    QTest::keyClick(editor, Qt::Key_Return);
    QCOMPARE(simulation->interactiveCurrentValue(ids.stock), std::optional<double>(-150.0));
    QCOMPARE(simulation->interactiveEditLog().size(), 1);
    QCOMPARE(simulation->interactiveEditLog().front().previousValue, 1.0);
    QCOMPARE(simulation->interactiveEditLog().front().newValue, -150.0);
    auto *history = window.findChild<QTableWidget *>("interactiveEditHistoryTable");
    QVERIFY(history);
    window.findChild<QDialog *>("runResultsDialog")->show();
    QTRY_COMPARE(history->rowCount(), 1);
    QCOMPARE(history->item(0, 3)->text(), QStringLiteral("Set"));
    QCOMPARE(history->item(0, 4)->text(), QStringLiteral("1"));
    QCOMPARE(history->item(0, 5)->text(), QStringLiteral("-150"));

    QTest::mouseClick(view->viewport(), Qt::LeftButton, Qt::NoModifier, point);
    QTRY_VERIFY(interactiveValueEditor(scene));
    editor = interactiveValueEditor(scene);
    QTest::keyClicks(editor, QStringLiteral("1"));
    QTest::keyClick(editor, Qt::Key_Return);
    QCOMPARE(simulation->interactiveCurrentValue(ids.stock), std::optional<double>(1.0));
    QVERIFY(simulation->interactiveEditLog().isEmpty());
    QCOMPARE(history->rowCount(), 0);

    scene->item(ids.rate)->setSelected(true);
    QTest::mouseClick(view->viewport(), Qt::LeftButton, Qt::NoModifier, point);
    QVERIFY(!interactiveValueEditor(scene));
    scene->clearSelection();
    item->setSelected(true);
    QTest::mousePress(view->viewport(), Qt::LeftButton, Qt::NoModifier, point);
    QTest::mouseMove(view->viewport(), point + QPoint(QApplication::startDragDistance() + 4, 0));
    QTest::mouseRelease(view->viewport(), Qt::LeftButton, Qt::NoModifier,
        point + QPoint(QApplication::startDragDistance() + 4, 0));
    QVERIFY(!interactiveValueEditor(scene));
    QVERIFY(simulation->interactiveEditLog().isEmpty());
    simulation->reset();
    QTRY_VERIFY(!simulation->interactiveSimulationEnabled());
    QTRY_VERIFY(!window.findChild<QToolBar *>("interactiveSimulationToolBar")->isVisible());
}

void TestInteractiveSimulationUi::automaticResultsForRunsAndLive()
{
    MainWindow window;
    window.show();
    auto *documents = window.findChild<DocumentController *>();
    auto *simulation = window.findChild<SimulationController *>();
    createModel(window);
    auto *dialog = window.findChild<QDialog *>("runResultsDialog");
    QVERIFY(dialog);
    QVERIFY(simulation->start("run1"));
    QTRY_VERIFY(!simulation->isBusy());
    QTRY_VERIFY(dialog->isVisible());
    dialog->hide();
    QVERIFY(simulation->start("run2"));
    QTRY_VERIFY(!simulation->isBusy());
    QTRY_VERIFY(dialog->isVisible());

    dialog->hide();
    ChartDefinition::Data chart;
    chart.type = ChartDefinition::Type::Graph;
    documents->createChart(chart, QPointF(400.0, 0.0));
    QVERIFY(simulation->start("run3"));
    QTRY_VERIFY(!simulation->isBusy());
    QVERIFY(!dialog->isVisible());

    MainWindow liveWindow;
    liveWindow.show();
    auto *liveDocuments = liveWindow.findChild<DocumentController *>();
    auto *liveSimulation = liveWindow.findChild<SimulationController *>();
    const ModelIds ids = createModel(liveWindow);
    auto *liveDialog = liveWindow.findChild<QDialog *>("runResultsDialog");
    liveDialog->resize(600, 300);
    liveWindow.findChild<QAction *>("liveSimulationAction")->trigger();
    QTRY_VERIFY(!liveSimulation->isBusy());
    QTRY_VERIFY(liveDialog->isVisible());
    liveDialog->hide();
    auto *liveScene = liveWindow.findChild<DiagramScene *>();
    liveScene->clearSelection();
    liveScene->item(ids.rate)->setSelected(true);
    QApplication::processEvents();
    ModelParameterSlider *slider = activeSlider(liveScene);
    QVERIFY(slider);
    const QRect sliderRect(slider->mapToGlobal(QPoint(0, 0)), slider->size());
    liveDocuments->setModelParameterValue(ids.rate, 3.0);
    QTRY_VERIFY(!liveSimulation->isBusy());
    QTRY_VERIFY(liveDialog->isVisible());
    QVERIFY(!liveDialog->frameGeometry().intersects(sliderRect));
    liveWindow.findChild<QAction *>("liveSimulationAction")->trigger();
}

void TestInteractiveSimulationUi::wfinvStepBoundary()
{
    MainWindow window;
    QVERIFY(window.openFile(QStringLiteral(QDS_WFINV_MDL_PATH)));
    auto *documents = window.findChild<DocumentController *>();
    auto *simulation = window.findChild<SimulationController *>();
    window.findChild<QAction *>("interactiveSimulationAction")->trigger();
    QVERIFY(simulation->interactiveSimulationEnabled());
    const EntityId sales = documents->document().findByName("sales")->id();
    const EntityId inventory = documents->document().findByName("Inventory")->id();
    const EntityId workforce = documents->document().findByName("Workforce")->id();
    QVERIFY(simulation->advanceInteractive(79));
    QCOMPARE(simulation->interactiveCurrentStep(), quint64(79));
    QCOMPARE(simulation->interactiveCurrentTime(), 19.75);
    QCOMPARE(simulation->interactiveCurrentValue(sales), std::optional<double>(100.0));
    QCOMPARE(simulation->interactiveCurrentValue(inventory), std::optional<double>(300.0));
    QCOMPARE(simulation->interactiveCurrentValue(workforce), std::optional<double>(100.0));
    QVERIFY(simulation->advanceInteractive(1));
    QCOMPARE(simulation->interactiveCurrentStep(), quint64(80));
    QCOMPARE(simulation->interactiveCurrentTime(), 20.0);
    QCOMPARE(simulation->interactiveCurrentValue(sales), std::optional<double>(150.0));
    QCOMPARE(simulation->interactiveCurrentValue(inventory), std::optional<double>(300.0));
    QCOMPARE(simulation->interactiveCurrentValue(workforce), std::optional<double>(100.0));
}

} // namespace

QObject *createTestInteractiveSimulationUi()
{
    return new TestInteractiveSimulationUi;
}

#include "TestInteractiveSimulation.moc"
