#include "AboutDialog.h"
#include "AppSettings.h"
#include "AppVersion.h"
#include "AppearanceSettingsPage.h"
#include "DefinitionEditorDialogs.h"
#include "DiagramItems.h"
#include "DiagramPalette.h"
#include "DiagramScene.h"
#include "DiagramView.h"
#include "DocumentController.h"
#include "Documentation.h"
#include "EditingSettingsPage.h"
#include "EquationEditor.h"
#include "MainWindow.h"
#include "ElementPropertyDialogs.h"
#include "ModelPanel.h"
#include "RecentFiles.h"
#include "Routing.h"
#include "ModelParameterSlider.h"
#include "SeriesTable.h"
#include "SettingsDialog.h"
#include "SessionSettingsPage.h"
#include "NumericSpinBox.h"
#include "SimulationController.h"
#include "CausesStripWidget.h"
#include "CausalAnalysisDialog.h"
#include "CausalChainDialog.h"
#include "CausalGraphView.h"
#include "LoopAnalysisDialog.h"
#include "RunsCompareModel.h"
#include "SimulationResultsWidget.h"
#include "SimulationTimeBoundsPage.h"
#include "SimulationTableModel.h"
#include "TimeSeriesChartWidget.h"
#include <core/Identifier.h>
#include <core/UnitAnalysis.h>
#include <core/UnitCatalog.h>
#include <core/simulation/Simulation.h>
#include <io/DocumentFile.h>
#include <io/XmileFile.h>

#include <QAbstractButton>
#include <QChart>
#include <QCheckBox>
#include <QClipboard>
#include <QComboBox>
#include <QCompleter>
#include <QVector>
#include <QDialog>
#include <QDir>
#include <QDockWidget>
#include <QDropEvent>
#include <QDoubleSpinBox>
#include <QElapsedTimer>
#include <QFile>
#include <QFileInfo>
#include <QFileDialog>
#include <QDialogButtonBox>
#include <QDesktopServices>
#include <QFocusEvent>
#include <QFontComboBox>
#include <QFrame>
#include <QGraphicsLineItem>
#include <QGraphicsPolygonItem>
#include <QGraphicsProxyWidget>
#include <QGraphicsSceneContextMenuEvent>
#include <QHeaderView>
#include <QHBoxLayout>
#include <QGraphicsSceneMouseEvent>
#include <QImageReader>
#include <QInputDialog>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QLocale>
#include <QLineSeries>
#include <QMenu>
#include <QMenuBar>
#include <QMessageBox>
#include <QMimeData>
#include <QMouseEvent>
#include <QPaintEvent>
#include <QPainter>
#include <QPointer>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QScreen>
#include <QScrollBar>
#include <QSettings>
#include <QSignalBlocker>
#include <QSlider>
#include <QSpinBox>
#include <QToolButton>
#include <QStackedWidget>
#include <QStandardPaths>
#include <QStyle>
#include <QStyleOption>
#include <QStyleOptionGraphicsItem>
#include <QStyleOptionToolButton>
#include <QStatusBar>
#include <QTemporaryDir>
#include <QTimer>
#include <QToolBar>
#include <QTreeWidget>
#include <QTableView>
#include <QTextLayout>
#include <QTabWidget>
#include <QTabBar>
#include <QValueAxis>
#include <QTranslator>
#include <QUrl>
#include <QWheelEvent>
#include <QRegularExpression>
#include <QtTest>

#include <cmath>
#include <limits>
#include <optional>

using namespace qds::core;

class PaintRegionRecorder : public QObject
{
public:
    QRegion region;

    bool eventFilter(QObject *watched, QEvent *event) override
    {
        if (event->type() == QEvent::Paint)
            region |= static_cast<QPaintEvent *>(event)->region();
        return QObject::eventFilter(watched, event);
    }
};

class SeriesTableTestHarness : public SeriesTable
{
public:
    using SeriesTable::contextMenuEvent;
};

class DeleteMenuOnShow : public QObject
{
public:
    bool eventFilter(QObject *watched, QEvent *event) override
    {
        auto *menu = qobject_cast<QMenu *>(watched);
        if (!menu || event->type() != QEvent::Show)
            return false;
        QAction *insert = menu->findChild<QAction *>(QStringLiteral("insertRowAction"));
        QAction *copy = menu->findChild<QAction *>(QStringLiteral("copyRangeAction"));
        QAction *paste = menu->findChild<QAction *>(QStringLiteral("pasteRangeAction"));
        QAction *remove = menu->findChild<QAction *>(QStringLiteral("deleteRowsAction"));
        if (!insert || !copy || !paste || !remove)
            return false;
        seen = true;
        remove->trigger();
        return false;
    }

    bool seen = false;
};

class TestSettingsScope
{
public:
    TestSettingsScope()
        : m_organization(QCoreApplication::organizationName())
        , m_application(QCoreApplication::applicationName())
        , m_font(QApplication::font())
    {
        QCoreApplication::setOrganizationName(QStringLiteral("ZhiChangSimTests"));
        QCoreApplication::setApplicationName(QStringLiteral("Appearance"));
        QSettings().clear();
    }

    ~TestSettingsScope()
    {
        QSettings().clear();
        QCoreApplication::setOrganizationName(m_organization);
        QCoreApplication::setApplicationName(m_application);
        QApplication::setFont(m_font);
    }

private:
    QString m_organization;
    QString m_application;
    QFont m_font;
};

QGraphicsProxyWidget *parameterEditorProxy(QGraphicsScene &scene)
{
    for (QGraphicsItem *item : scene.items()) {
        auto *proxy = qgraphicsitem_cast<QGraphicsProxyWidget *>(item);
        if (proxy && proxy->widget() && proxy->widget()->objectName() == QStringLiteral("modelParameterSliderWidget"))
            return proxy;
    }
    return nullptr;
}

QWidget *parameterEditorWidget(QGraphicsScene &scene)
{
    QGraphicsProxyWidget *proxy = parameterEditorProxy(scene);
    return proxy ? proxy->widget() : nullptr;
}

QRect sliderHandleRect(QSlider *slider)
{
    QStyleOptionSlider option;
    option.initFrom(slider);
    option.minimum = slider->minimum();
    option.maximum = slider->maximum();
    option.orientation = slider->orientation();
    option.singleStep = slider->singleStep();
    option.pageStep = slider->pageStep();
    option.sliderPosition = slider->sliderPosition();
    option.sliderValue = slider->value();
    option.subControls = QStyle::SC_SliderGroove | QStyle::SC_SliderHandle;
    return slider->style()->subControlRect(QStyle::CC_Slider, &option, QStyle::SC_SliderHandle, slider);
}

DiagramItem *creationPreviewItem(QGraphicsScene &scene)
{
    for (QGraphicsItem *item : scene.items()) {
        auto *diagramItem = dynamic_cast<DiagramItem *>(item);
        if (diagramItem && diagramItem->objectName() == QStringLiteral("creationPreview"))
            return diagramItem;
    }
    return nullptr;
}

QAction *editorToolAction(MainWindow &window, const QString &name)
{
    for (QAction *action : window.findChildren<QAction *>()) {
        if (action->isCheckable() && action->text() == name)
            return action;
    }
    return nullptr;
}

void clickToolButtonAction(QWidget *button)
{
    QPoint actionPoint = button->rect().center();
    auto *toolButton = qobject_cast<QToolButton *>(button);
    if (toolButton && toolButton->popupMode() == QToolButton::MenuButtonPopup) {
        QStyleOptionToolButton option;
        option.initFrom(toolButton);
        option.subControls = QStyle::SC_ToolButton | QStyle::SC_ToolButtonMenu;
        option.features = QStyleOptionToolButton::MenuButtonPopup;
        const QRect menuRect = toolButton->style()->subControlRect(QStyle::CC_ToolButton, &option,
            QStyle::SC_ToolButtonMenu, toolButton);
        QRect actionRect = toolButton->rect();
        actionRect.setRight(menuRect.left() - 1);
        actionPoint = actionRect.center();
    }
    QTest::mouseClick(button, Qt::LeftButton, Qt::NoModifier, actionPoint);
}

void clickScene(DiagramView &view, const QPointF &scenePosition)
{
    const QPoint point = view.mapFromScene(scenePosition);
    QMouseEvent press(QEvent::MouseButtonPress, point, view.viewport()->mapToGlobal(point),
        Qt::LeftButton, Qt::LeftButton, Qt::NoModifier);
    QApplication::sendEvent(view.viewport(), &press);
    QMouseEvent release(QEvent::MouseButtonRelease, point, view.viewport()->mapToGlobal(point),
        Qt::LeftButton, Qt::NoButton, Qt::NoModifier);
    QApplication::sendEvent(view.viewport(), &release);
}

void editSelectedFormula(MainWindow &window, const QString &name, const QString &equation)
{
    QTimer::singleShot(0, &window, [&window, name, equation]() {
        auto *dialog = qobject_cast<ModelElementEditorDialog *>(QApplication::activeModalWidget());
        if (!dialog)
            return;
        auto *nameEdit = dialog->findChild<QLineEdit *>(QStringLiteral("nameEdit"));
        auto *equationEdit = dialog->findChild<EquationEditor *>(QStringLiteral("equationEdit"));
        if (!nameEdit || !equationEdit)
            return;
        nameEdit->clear();
        QTest::keyClicks(nameEdit, name);
        equationEdit->clear();
        QTest::keyClicks(equationEdit, equation);
        dialog->accept();
    });
    window.findChild<QAction *>(QStringLiteral("formulaEditorAction"))->trigger();
    QApplication::processEvents();
}

void clickConnection(DiagramView &view, const QPointF &from, const QPointF &to)
{
    const QPoint start = view.mapFromScene(from);
    const QPoint end = view.mapFromScene(to);
    QMouseEvent press(QEvent::MouseButtonPress, start, view.viewport()->mapToGlobal(start),
        Qt::LeftButton, Qt::LeftButton, Qt::NoModifier);
    QApplication::sendEvent(view.viewport(), &press);
    QMouseEvent startRelease(QEvent::MouseButtonRelease, start, view.viewport()->mapToGlobal(start),
        Qt::LeftButton, Qt::NoButton, Qt::NoModifier);
    QApplication::sendEvent(view.viewport(), &startRelease);
    QMouseEvent move(QEvent::MouseMove, end, view.viewport()->mapToGlobal(end),
        Qt::NoButton, Qt::NoButton, Qt::NoModifier);
    QApplication::sendEvent(view.viewport(), &move);
    QMouseEvent endPress(QEvent::MouseButtonPress, end, view.viewport()->mapToGlobal(end),
        Qt::LeftButton, Qt::LeftButton, Qt::NoModifier);
    QApplication::sendEvent(view.viewport(), &endPress);
    QMouseEvent release(QEvent::MouseButtonRelease, end, view.viewport()->mapToGlobal(end),
        Qt::LeftButton, Qt::NoButton, Qt::NoModifier);
    QApplication::sendEvent(view.viewport(), &release);
}

void sendViewMouseMove(DiagramView &view, const QPoint &position)
{
    QMouseEvent event(QEvent::MouseMove, position, view.viewport()->mapToGlobal(position),
        Qt::NoButton, Qt::NoButton, Qt::NoModifier);
    QApplication::sendEvent(view.viewport(), &event);
}

QGraphicsProxyWidget *inlineNameEditorProxy(QGraphicsScene &scene)
{
    for (QGraphicsItem *item : scene.items()) {
        if (auto *proxy = qgraphicsitem_cast<QGraphicsProxyWidget *>(item)) {
            if (auto *editor = qobject_cast<QLineEdit *>(proxy->widget()); editor && editor->objectName() == QStringLiteral("inlineNameEditor"))
                return proxy;
        }
    }
    return nullptr;
}

QLineEdit *inlineNameEditor(QGraphicsScene &scene)
{
    QGraphicsProxyWidget *proxy = inlineNameEditorProxy(scene);
    return proxy ? qobject_cast<QLineEdit *>(proxy->widget()) : nullptr;
}

QImage viewportImage(DiagramView &view)
{
    if (QGuiApplication::platformName() == QStringLiteral("windows"))
        return QGuiApplication::primaryScreen()->grabWindow(view.viewport()->winId()).toImage();
    return view.grab().toImage();
}

int itemColorCount(const QImage &image, DiagramView &view, const QGraphicsItem *item, const QColor &color)
{
    const QRect area = view.mapFromScene(item->sceneBoundingRect()).boundingRect().intersected(image.rect());
    int count = 0;
    for (int y = area.top(); y <= area.bottom(); ++y) {
        for (int x = area.left(); x <= area.right(); ++x)
            count += image.pixelColor(x, y) == color ? 1 : 0;
    }
    return count;
}

QColor syntaxColorAt(const QTextDocument &document, int position)
{
    const QTextBlock block = document.findBlock(position);
    if (!block.isValid() || !block.layout())
        return {};
    for (const QTextLayout::FormatRange &range : block.layout()->formats()) {
        if (position >= range.start && position < range.start + range.length)
            return range.format.foreground().color();
    }
    return {};
}

void verifySettingsDialogPresentation(SettingsDialog *dialog, int expectedPages)
{
    auto *list = dialog->findChild<QListWidget *>(QStringLiteral("settingsPageList"));
    auto *pages = dialog->findChild<QStackedWidget *>(QStringLiteral("settingsPages"));
    QVERIFY(list && pages && dialog->layout());
    QCOMPARE(dialog->layout()->contentsMargins(), QMargins(6, 6, 6, 6));
    QCOMPARE(dialog->layout()->spacing(), 6);
    QVERIFY(pages->parentWidget()->layout());
    QCOMPARE(pages->parentWidget()->layout()->contentsMargins(), QMargins(0, 0, 0, 0));
    QCOMPARE(pages->parentWidget()->layout()->spacing(), 6);
    QCOMPARE(list->count(), expectedPages);
    QVector<QImage> renderedIcons;
    for (int index = 0; index < list->count(); ++index) {
        const QImage rendered = list->item(index)->icon().pixmap(24, 24).toImage();
        QVERIFY(!rendered.isNull());
        QVERIFY2(!renderedIcons.contains(rendered), qPrintable(QStringLiteral("Duplicate icon at row %1").arg(index)));
        renderedIcons.push_back(rendered);
        auto *page = qobject_cast<SettingsPage *>(pages->widget(index));
        QVERIFY(page && page->layout());
        QCOMPARE(page->layout()->contentsMargins(), QMargins(0, 0, 0, 0));
    }
}

class TestEditor : public QObject
{
    Q_OBJECT

public slots:
    void captureDocumentationUrl(const QUrl &url) { m_documentationUrl = url; }

private:
    QUrl m_documentationUrl;

private slots:
    void createUndoRedo();
    void loopIdentifierUndoRedo();
    void loopIdentifierToolsAndEditing();
    void connectorAnnotationUndoRedo();
    void connectorAnnotationTools();
    void dataVariableProjection();
    void renameAndEquationUndo();
    void diagramChangeNotifications();
    void inlineRenameUndoRedo();
    void flowAndCommentInlineEditing();
    void namesAllowSpaces();
    void commentContentEditing();
    void formulaEditorDialog();
    void definitionEditorDialogs();
    void definitionTypeSwitching();
    void seriesTableContextAndDeletion();
    void elementPropertyDialogActions();
    void modelPanelDestruction();
    void controllerBeforeSceneDestruction();
    void sceneBeforeDependentsDestruction();
    void routedItemEndpointDestruction();
    void fontStyleUndoRedo();
    void moveUndoRedo();
    void undoRedoCanvasRepaint();
    void directConnectorMoveUndoRepaint();
    void multipleFlowConnectorsMoveUndoRepaint();
    void flowAndCascadeRestore();
    void routeUndoRedo();
    void replaceDocumentResetsScene();
    void missingViewImportProjectsAllVariables();
    void connectorValidation();
    void connectionDeleteUndo();
    void layoutOperations();
    void gridAndSceneBounds();
    void viewOperations();
    void cloudShapeAndBoundary();
    void connectorLabelClipping();
    void variableRectangleAndFlowLabelHit();
    void routeModesAndGeometry();
    void bezierControlGeometry();
    void flowRoutesAndValveGeometry();
    void bidirectionalFlowBoundaries();
    void flowLabelRepaint();
    void flowDefaultAndSelectionColors();
    void bezierControlGuideRendering();
    void controlPointMouseRepaint();
    void automaticControlPointMouseEdit();
    void controlPointDoubleClick();
    void reconnectUndo();
    void boundaryEndpoints();
    void sirCanvasConnections();
    void endpointHandleReconnect();
    void flowEndpointPreviewDependentsRepaint();
    void connectorEndpointCrossingRepaint();
    void endpointTargetHighlight();
    void flowEndpointPreviewValidation();
    void connectorMoveRepaint();
    void connectorDragSelectionRepaint();
    void rubberBandReverseRepaint();
    void automaticAndRelativeRoutePoints();
    void spatialIndexAndRouter();
    void equationEditor();
    void semanticHighlighting();
    void clipboardOperations();
    void modelPanelSearchAndSorting();
    void modelPanelContextActions();
    void modelPanelVariableSelection();
    void toolbarClickPreviewPlacement();
    void rubberConnectionAndSelection();
    void connectToolTargetsFlow();
    void connectionContextMenu();
    void orthogonalArrowDirections();
    void actionIcons();
    void unifiedIdUndoRedo();
    void lookupClipboardUndo();
    void lookupAlternativesEditorAndClipboard();
    void lookupAlternativesDraftEditor();
    void lookupParameterChoiceEditorRevision();
    void modifierDragOperations();
    void ctrlDragCopyPreview();
    void fileDropOpen();
    void mdlOpenAndDrop();
    void documentTitlesAndSaveNames();
    void applicationVersion();
    void pngExportAndClipboard();
    void workspaceRestore();
    void simulationControls();
    void externalDataAnalysisActions();
    void mdlStyleUiSimulation();
    void lockAndModelParameterSlider();
    void wfinvModelParameterSliderDrag();
    void lockDuringSimulation();
    void stockDiagnosticPresentation();
    void diagramConsistencyPresentation();
    void unitsCheckPresentation();
    void validationEmptyFeedback();
    void causalAnalysisDialog();
    void loopAnalysisDialog();
    void resultsDialog();
    void resultsWithoutRunsAndIndependentSelection();
    void causesStripGraph();
    void runsCompare();
    void resultsAutoOpenCurrentRun();
    void simulationSettingsAction();
    void appSettingsDialog();
    void appSettingsTooltips();
    void documentationActions();
    void aboutDialog();
    void stockInitialValuePresentation();
    void recoveryRestoresWorkspace();
    void normalCloseDeletesRecovery();
    void statusIndicators();
    void layerVisibility();
    void layerMenus();
    void windowLayoutPersistence();
    void menuOrganization();
    void simplifiedChineseTranslation();
};

void TestEditor::createUndoRedo()
{
    DocumentController controller;
    DiagramScene scene(&controller);
    const EntityId id = controller.createVariable(ElementKind::Stock, QPointF(10.0, 20.0));
    QVERIFY(scene.item(id));
    QCOMPARE(controller.document().view(kDefaultViewId).position(id), Vec2({10.0, 20.0}));
    controller.undoStack().undo();
    QVERIFY(controller.document().find(id) == nullptr);
    QVERIFY(scene.item(id) == nullptr);
    controller.undoStack().redo();
    QVERIFY(scene.item(id));
    QCOMPARE(controller.document().find(id)->id(), id);
}

void TestEditor::loopIdentifierUndoRedo()
{
    DocumentController controller;
    DiagramScene scene(&controller);
    const EntityId b1 = controller.createLoopIdentifier(LoopKind::Balancing, LoopDirection::Clockwise, {}, QPointF());
    const EntityId b2 = controller.createLoopIdentifier(LoopKind::Balancing, LoopDirection::Clockwise, {}, QPointF(100.0, 0.0));
    const EntityId r1 = controller.createLoopIdentifier(LoopKind::Reinforcing, LoopDirection::Clockwise, {}, QPointF(200.0, 0.0));
    ChangeNotification last;
    connect(&controller, &DocumentController::documentChanged, this, [&last](const ChangeNotification &notification) {
        last = notification;
    });
    QVERIFY(controller.setLoopIdentifier(b1, LoopKind::Reinforcing, LoopDirection::CounterClockwise, "Growth"));
    QCOMPARE(dynamic_cast<ViewObjectItem *>(scene.item(b1))->loopLabel(), QString("R2"));
    QCOMPARE(dynamic_cast<ViewObjectItem *>(scene.item(b2))->loopLabel(), QString("B1"));
    QCOMPARE(dynamic_cast<ViewObjectItem *>(scene.item(r1))->loopLabel(), QString("R1"));
    QVERIFY(last.diagramUpdated.contains(b1));
    QVERIFY(last.diagramUpdated.contains(b2));

    controller.undoStack().undo();
    QCOMPARE(dynamic_cast<ViewObjectItem *>(scene.item(b1))->loopLabel(), QString("B1"));
    QCOMPARE(dynamic_cast<ViewObjectItem *>(scene.item(b2))->loopLabel(), QString("B2"));
    QCOMPARE(dynamic_cast<ViewObjectItem *>(scene.item(b1))->loopDirection(), LoopDirection::Clockwise);
    controller.undoStack().redo();
    QCOMPARE(dynamic_cast<ViewObjectItem *>(scene.item(b1))->loopLabel(), QString("R2"));
    QCOMPARE(dynamic_cast<ViewObjectItem *>(scene.item(b2))->loopLabel(), QString("B1"));

    const ClipboardData clipboard = controller.copyElements({b1, b2});
    const QVector<EntityId> pasted = controller.pasteClipboard(clipboard, QPointF(20.0, 20.0));
    QCOMPARE(pasted.size(), 2);
    QCOMPARE(dynamic_cast<ViewObjectItem *>(scene.item(pasted[0]))->loopLabel(), QString("R3"));
    QCOMPARE(dynamic_cast<ViewObjectItem *>(scene.item(pasted[1]))->loopLabel(), QString("B2"));
    QCOMPARE(dynamic_cast<ViewObjectItem *>(scene.item(pasted[0]))->text(), QString("Growth"));
    controller.undoStack().undo();
    QVERIFY(!scene.item(pasted[0]));
    QVERIFY(!scene.item(pasted[1]));

    controller.removeElements({r1});
    QCOMPARE(dynamic_cast<ViewObjectItem *>(scene.item(b1))->loopLabel(), QString("R1"));
    controller.undoStack().undo();
    QVERIFY(scene.item(r1));
    QCOMPARE(dynamic_cast<ViewObjectItem *>(scene.item(b1))->loopLabel(), QString("R2"));
    QCOMPARE(dynamic_cast<ViewObjectItem *>(scene.item(r1))->loopLabel(), QString("R1"));
    controller.undoStack().redo();
    QVERIFY(!scene.item(r1));
    QCOMPARE(dynamic_cast<ViewObjectItem *>(scene.item(b1))->loopLabel(), QString("R1"));
}

void TestEditor::loopIdentifierToolsAndEditing()
{
    MainWindow window;
    auto *scene = window.findChild<DiagramScene *>();
    auto *controller = window.findChild<DocumentController *>();
    auto *loopButton = window.findChild<QToolButton *>(QStringLiteral("loopToolButton"));
    auto *reinforcing = window.findChild<QAction *>(QStringLiteral("reinforcingLoopAction"));
    auto *balancing = window.findChild<QAction *>(QStringLiteral("balancingLoopAction"));
    QVERIFY(scene && controller && loopButton && reinforcing && balancing);
    reinforcing->trigger();
    QCOMPARE(loopButton->defaultAction(), reinforcing);
    QCOMPARE(scene->tool(), DiagramScene::Tool::AddLoop);
    QCOMPARE(scene->loopCreationKind(), LoopKind::Reinforcing);
    const EntityId loop = scene->createElementAt(ElementKind::LoopIdentifier, QPointF(23.0, 37.0));
    QVERIFY(loop != 0);
    QCOMPARE(scene->tool(), DiagramScene::Tool::AddLoop);
    auto *item = dynamic_cast<ViewObjectItem *>(scene->item(loop));
    QVERIFY(item);
    QCOMPARE(item->loopLabel(), QString("R1"));
    QCOMPARE(item->pos(), QPointF(20.0, 40.0));
    QVERIFY(item->labelRect().contains(QPointF(0.0, 40.0)));

    DisplayPropertiesDialog dialog(controller, loop);
    auto *nameEdit = dialog.findChild<QPlainTextEdit *>(QStringLiteral("loopNameEdit"));
    QVERIFY(nameEdit);
    nameEdit->setPlainText(QStringLiteral("Growth\nEngine"));
    dialog.accept();
    QCOMPARE(item->text(), QStringLiteral("Growth\nEngine"));

    struct MenuState {
        bool executed = false;
        bool valid = false;
    };
    auto state = std::make_shared<MenuState>();
    QTimer::singleShot(0, scene, [state]() {
        state->executed = true;
        auto *menu = qobject_cast<QMenu *>(QApplication::activePopupWidget());
        if (!menu)
            return;
        QMenu *types = menu->findChild<QMenu *>(QStringLiteral("loopTypeMenu"));
        QMenu *directions = menu->findChild<QMenu *>(QStringLiteral("loopDirectionMenu"));
        if (!types || !directions)
            return;
        state->valid = types->actions().size() == 3 && directions->actions().size() == 2;
        for (QAction *action : types->actions()) {
            if (action->text() == QStringLiteral("Balancing loop"))
                action->trigger();
        }
        directions->actions().back()->trigger();
        menu->close();
    });
    QGraphicsSceneContextMenuEvent context(QEvent::GraphicsSceneContextMenu);
    context.setReason(QGraphicsSceneContextMenuEvent::Mouse);
    context.setScenePos(item->pos());
    context.setScreenPos(QPoint(100, 100));
    QApplication::sendEvent(scene, &context);
    QVERIFY(state->executed);
    QVERIFY(state->valid);
    QCOMPARE(item->loopLabel(), QString("B1"));
    QCOMPARE(item->loopDirection(), LoopDirection::CounterClockwise);

    scene->setEditingLocked(true);
    auto lockedState = std::make_shared<MenuState>();
    QTimer::singleShot(0, scene, [lockedState]() {
        lockedState->executed = true;
        auto *menu = qobject_cast<QMenu *>(QApplication::activePopupWidget());
        QMenu *types = menu ? menu->findChild<QMenu *>(QStringLiteral("loopTypeMenu")) : nullptr;
        QMenu *directions = menu ? menu->findChild<QMenu *>(QStringLiteral("loopDirectionMenu")) : nullptr;
        lockedState->valid = types && directions && !types->isEnabled() && !directions->isEnabled();
        if (menu)
            menu->close();
    });
    QApplication::sendEvent(scene, &context);
    QVERIFY(lockedState->executed);
    QVERIFY(lockedState->valid);

    MainWindow importedWindow;
    QVERIFY(importedWindow.openFile(QStringLiteral(QDS_WFINV_MDL_PATH)));
    auto *importedController = importedWindow.findChild<DocumentController *>();
    auto *importedScene = importedWindow.findChild<DiagramScene *>();
    QVERIFY(importedController && importedScene);
    int importedLoops = 0;
    for (const ViewElement *element : importedController->document().view(kDefaultViewId).elements()) {
        if (element->kind() != ElementKind::LoopIdentifier)
            continue;
        ++importedLoops;
        auto *importedItem = dynamic_cast<ViewObjectItem *>(importedScene->item(element->id()));
        QVERIFY(importedItem);
        QCOMPARE(importedItem->loopLabel(), QString("B1"));
        QCOMPARE(importedItem->loopDirection(), LoopDirection::Clockwise);
    }
    QCOMPARE(importedLoops, 1);
}

void TestEditor::connectorAnnotationUndoRedo()
{
    DocumentController controller;
    DiagramScene scene(&controller);
    const EntityId stock = controller.createVariable(ElementKind::Stock, QPointF());
    const EntityId auxiliary = controller.createVariable(ElementKind::Variable, QPointF(240.0, 0.0));
    const EntityId connector = controller.createConnector(stock, auxiliary, ConnectorPolarity::Positive);
    auto *arrow = dynamic_cast<ArrowItem *>(scene.item(connector));
    QVERIFY(arrow);
    QCOMPARE(arrow->polarity(), ConnectorPolarity::Positive);
    QVERIFY(!arrow->hasDelayMark());
    ChangeNotification last;
    connect(&controller, &DocumentController::documentChanged, this, [&last](const ChangeNotification &notification) {
        last = notification;
    });
    QVERIFY(controller.setConnectorAnnotations(connector, ConnectorPolarity::Negative, true));
    QCOMPARE(arrow->polarity(), ConnectorPolarity::Negative);
    QVERIFY(arrow->hasDelayMark());
    QCOMPARE(arrow->delayMarks().size(), 2);
    QVERIFY(!arrow->polarityPosition().isNull());
    QVERIFY(last.diagramUpdated.contains(connector));
    controller.undoStack().undo();
    QCOMPARE(arrow->polarity(), ConnectorPolarity::Positive);
    QVERIFY(!arrow->hasDelayMark());
    controller.undoStack().redo();
    QCOMPARE(arrow->polarity(), ConnectorPolarity::Negative);
    QVERIFY(arrow->hasDelayMark());

    const ClipboardData clipboard = controller.copyElements({stock, auxiliary, connector});
    const QVector<EntityId> pasted = controller.pasteClipboard(clipboard, QPointF(20.0, 20.0));
    QCOMPARE(pasted.size(), 3);
    const auto *pastedArrow = dynamic_cast<ArrowItem *>(scene.item(pasted.back()));
    QVERIFY(pastedArrow);
    QCOMPARE(pastedArrow->polarity(), ConnectorPolarity::Negative);
    QVERIFY(pastedArrow->hasDelayMark());
    controller.undoStack().undo();

    const EntityId comment = controller.createComment("Note", QPointF(-240.0, 0.0));
    const EntityId commentLink = controller.createConnector(comment, auxiliary, ConnectorPolarity::Negative);
    QCOMPARE(commentLink, EntityId(0));
    QVERIFY(!scene.item(commentLink));
    QVERIFY(dynamic_cast<const Comment *>(controller.document().find(comment)));
}

void TestEditor::connectorAnnotationTools()
{
    MainWindow window;
    window.show();
    QVERIFY(QTest::qWaitForWindowExposed(&window));
    auto *controller = window.findChild<DocumentController *>();
    auto *scene = window.findChild<DiagramScene *>();
    auto *view = window.findChild<DiagramView *>();
    auto *button = window.findChild<QToolButton *>(QStringLiteral("connectorToolButton"));
    auto *positive = window.findChild<QAction *>(QStringLiteral("positiveConnectorAction"));
    auto *negative = window.findChild<QAction *>(QStringLiteral("negativeConnectorAction"));
    QVERIFY(controller && scene && view && button && positive && negative);
    const EntityId source = controller->createVariable(ElementKind::Stock, QPointF(0.0, 0.0));
    const EntityId target = controller->createVariable(ElementKind::Variable, QPointF(240.0, 0.0));
    positive->trigger();
    QCOMPARE(button->defaultAction(), positive);
    QCOMPARE(scene->creationPolarity(), ConnectorPolarity::Positive);
    QTest::mouseClick(view->viewport(), Qt::LeftButton, Qt::NoModifier,
        view->mapFromScene(scene->item(source)->center()));
    QTest::mouseClick(view->viewport(), Qt::LeftButton, Qt::NoModifier,
        view->mapFromScene(scene->item(target)->center()));
    const EntityId connector = source + target;
    auto *arrow = dynamic_cast<ArrowItem *>(scene->item(connector));
    QVERIFY(arrow);
    QCOMPARE(arrow->polarity(), ConnectorPolarity::Positive);
    QCOMPARE(scene->tool(), DiagramScene::Tool::Connect);
    QCOMPARE(scene->creationPolarity(), ConnectorPolarity::Positive);
    scene->setTool(DiagramScene::Tool::Select);
    scene->clearSelection();

    struct MenuState {
        bool executed = false;
        bool valid = false;
    };
    auto state = std::make_shared<MenuState>();
    QTimer::singleShot(100, scene, [state]() {
        state->executed = true;
        auto *menu = qobject_cast<QMenu *>(QApplication::activePopupWidget());
        QMenu *polarity = menu ? menu->findChild<QMenu *>(QStringLiteral("connectorPolarityMenu")) : nullptr;
        QAction *delay = menu ? menu->findChild<QAction *>(QStringLiteral("connectorDelayAction")) : nullptr;
        if (!polarity || !delay) {
            if (menu)
                menu->close();
            return;
        }
        state->valid = polarity->actions().size() == 3 && delay->isCheckable();
        polarity->actions().back()->trigger();
        delay->trigger();
        menu->close();
    });
    QGraphicsSceneContextMenuEvent context(QEvent::GraphicsSceneContextMenu);
    context.setReason(QGraphicsSceneContextMenuEvent::Mouse);
    context.setScenePos(arrow->geometryPath().pointAtPercent(0.5));
    context.setScreenPos(QPoint(100, 100));
    QApplication::sendEvent(scene, &context);
    QVERIFY(state->executed);
    QVERIFY(state->valid);
    QCOMPARE(arrow->polarity(), ConnectorPolarity::Negative);
    QVERIFY(arrow->hasDelayMark());

    scene->setEditingLocked(true);
    scene->clearSelection();
    auto lockedState = std::make_shared<MenuState>();
    QTimer::singleShot(100, scene, [lockedState]() {
        lockedState->executed = true;
        auto *menu = qobject_cast<QMenu *>(QApplication::activePopupWidget());
        QMenu *polarity = menu ? menu->findChild<QMenu *>(QStringLiteral("connectorPolarityMenu")) : nullptr;
        QAction *delay = menu ? menu->findChild<QAction *>(QStringLiteral("connectorDelayAction")) : nullptr;
        lockedState->valid = polarity && delay && !polarity->isEnabled() && !delay->isEnabled();
        if (menu)
            menu->close();
    });
    QApplication::sendEvent(scene, &context);
    QVERIFY(lockedState->executed);
    QVERIFY(lockedState->valid);
}

void TestEditor::dataVariableProjection()
{
    DocumentController controller;
    DiagramScene scene(&controller);
    const EntityId id = controller.createVariable(ElementKind::Data, QPointF(10.0, 20.0));
    QVERIFY(id);
    QVERIFY(dynamic_cast<VariableItem *>(scene.item(id)));
    controller.undoStack().undo();
    QVERIFY(!scene.item(id));
    controller.undoStack().redo();
    QVERIFY(dynamic_cast<VariableItem *>(scene.item(id)));
}

void TestEditor::renameAndEquationUndo()
{
    DocumentController controller;
    DiagramScene scene(&controller);
    const EntityId id = controller.createVariable(ElementKind::Stock, QPointF());
    QVERIFY(controller.renameElement(id, QStringLiteral("Population")));
    controller.setInitialEquation(id, QStringLiteral("100"));
    controller.setUnit(id, QStringLiteral("people"));
    controller.setComment(id, QStringLiteral("Population stock"));
    const auto *model = static_cast<const ModelElement *>(controller.document().find(id));
    QCOMPARE(model->unit(), QString("people"));
    QCOMPARE(model->comment(), QString("Population stock"));
    controller.undoStack().undo();
    controller.undoStack().undo();
    QCOMPARE(dynamic_cast<VariableItem *>(scene.item(id))->name(), QStringLiteral("Population"));
    controller.undoStack().undo();
    QCOMPARE(dynamic_cast<const Stock *>(controller.document().find(id))->initialEquation(), QString());
    controller.undoStack().undo();
    QCOMPARE(static_cast<const ModelElement *>(controller.document().find(id))->displayName(), QString("Stock1"));
    controller.undoStack().redo();
    controller.undoStack().redo();
    QCOMPARE(dynamic_cast<const Stock *>(controller.document().find(id))->initialEquation(), QString("100"));
    QVERIFY(!controller.renameElement(id, QString()));
}

void TestEditor::diagramChangeNotifications()
{
    DocumentController controller;
    DiagramScene scene(&controller);
    const EntityId variable = controller.createVariable(ElementKind::Variable, QPointF());
    controller.setEquation(variable, "2");
    QVERIFY(controller.setModelParameter(variable, true));
    const EntityId firstStock = controller.createVariable(ElementKind::Stock, QPointF(200.0, 0.0));
    const EntityId secondStock = controller.createVariable(ElementKind::Stock, QPointF(400.0, 0.0));
    const EntityId cloud = controller.createCloud(QPointF(0.0, 200.0));
    const EntityId flow = controller.createFlow(firstStock, cloud);
    const EntityId connector = controller.createConnector(variable, firstStock);
    const EntityId comment = controller.createComment("before", QPointF(0.0, 400.0));
    ChangeNotification last;
    connect(&controller, &DocumentController::documentChanged, this, [&last](const ChangeNotification &notification) {
        last = notification;
    });

    controller.setEquation(variable, "3");
    QCOMPARE(last.updated, QVector<EntityId> {variable});
    QCOMPARE(last.diagramUpdated, QVector<EntityId> {variable});
    QCOMPARE(dynamic_cast<VariableItem *>(scene.item(variable))->parameterValue().value_or(0.0), 3.0);
    controller.undoStack().undo();
    QCOMPARE(last.updated, QVector<EntityId> {variable});
    QCOMPARE(last.diagramUpdated, QVector<EntityId> {variable});
    QCOMPARE(dynamic_cast<VariableItem *>(scene.item(variable))->parameterValue().value_or(0.0), 2.0);
    controller.undoStack().redo();
    QCOMPARE(last.updated, QVector<EntityId> {variable});
    QCOMPARE(last.diagramUpdated, QVector<EntityId> {variable});
    QCOMPARE(dynamic_cast<VariableItem *>(scene.item(variable))->parameterValue().value_or(0.0), 3.0);

    QVERIFY(controller.setParameterRange(variable, SimulationRange {0.0, 10.0, 1.0}));
    QCOMPARE(last.updated, QVector<EntityId> {variable});
    QVERIFY(last.diagramUpdated.isEmpty());
    controller.renameElement(variable, "renamed");
    QCOMPARE(last.updated, QVector<EntityId> {variable});
    QCOMPARE(last.diagramUpdated, QVector<EntityId> {variable});
    QCOMPARE(dynamic_cast<VariableItem *>(scene.item(variable))->name(), QStringLiteral("renamed"));
    controller.undoStack().undo();
    QCOMPARE(last.diagramUpdated, QVector<EntityId> {variable});
    controller.undoStack().redo();
    QCOMPARE(last.diagramUpdated, QVector<EntityId> {variable});

    controller.moveElements({{variable, QPointF(20.0, 30.0)}});
    QCOMPARE(last.diagramUpdated, QVector<EntityId> {variable});
    QFont font;
    font.setPointSize(16);
    controller.setFontStyle(variable, font);
    QCOMPARE(last.diagramUpdated, QVector<EntityId> {variable});
    controller.setCommentContent(comment, "after");
    QCOMPARE(last.diagramUpdated, QVector<EntityId> {comment});
    QVERIFY(controller.reconnectFlow(flow, secondStock, cloud));
    QCOMPARE(last.diagramUpdated, QVector<EntityId> {flow});
    QVERIFY(controller.reconnectConnector(connector, variable, secondStock));
    QCOMPARE(last.diagramUpdated, QVector<EntityId> {connector});
    Route route = controller.document().view(kDefaultViewId).route(connector);
    route.locked = !route.locked;
    controller.setRoute(connector, route);
    QCOMPARE(last.diagramUpdated, QVector<EntityId> {connector});
}

void TestEditor::inlineRenameUndoRedo()
{
    DocumentController controller;
    DiagramScene scene(&controller);
    const EntityId stock = controller.createVariable(ElementKind::Stock, QPointF());
    controller.createVariable(ElementKind::Variable, QPointF(0.0, 200.0));
    const EntityId cloud = controller.createCloud(QPointF(400.0, 0.0));
    const EntityId flow = controller.createFlow(stock, cloud);
    DiagramView view(&scene);
    view.resize(800, 600);
    view.centerOn(QPointF(200.0, 0.0));
    view.show();
    QVERIFY(QTest::qWaitForWindowExposed(&view));

    const QPoint stockText = view.mapFromScene(scene.item(stock)->center());
    sendViewMouseMove(view, stockText);
    QTRY_COMPARE(view.viewport()->cursor().shape(), Qt::OpenHandCursor);
    QTest::mouseClick(view.viewport(), Qt::LeftButton, Qt::NoModifier, stockText);
    QVERIFY(scene.item(stock)->isSelected());
    QVERIFY(!inlineNameEditor(scene));
    sendViewMouseMove(view, stockText);
    QTRY_COMPARE(view.viewport()->cursor().shape(), Qt::PointingHandCursor);
    QTest::mouseClick(view.viewport(), Qt::LeftButton, Qt::NoModifier, stockText);
    QLineEdit *editor = inlineNameEditor(scene);
    QVERIFY(editor);
    QCOMPARE(editor->cursor().shape(), Qt::IBeamCursor);
    QCOMPARE(editor->text(), QStringLiteral("Stock1"));
    QVERIFY(editor->styleSheet().contains(QStringLiteral("border: 2px solid")));
    if (QGuiApplication::platformName() == QStringLiteral("windows")) {
        QTest::qWait(20);
        QGraphicsProxyWidget *proxy = inlineNameEditorProxy(scene);
        QVERIFY(proxy);
        QVERIFY(itemColorCount(view.grab().toImage(), view, proxy, diagram_palette::SelectionColor) > 0);
    }
    editor->setText(QStringLiteral("Population"));
    QTest::keyClick(editor, Qt::Key_Return);
    QVERIFY(!inlineNameEditor(scene));
    QCOMPARE(static_cast<const ModelElement *>(controller.document().find(stock))->displayName(), QString("Population"));
    QCOMPARE(dynamic_cast<VariableItem *>(scene.item(stock))->name(), QStringLiteral("Population"));
    controller.undoStack().undo();
    QCOMPARE(static_cast<const ModelElement *>(controller.document().find(stock))->displayName(), QString("Stock1"));
    controller.undoStack().redo();
    QCOMPARE(static_cast<const ModelElement *>(controller.document().find(stock))->displayName(), QString("Population"));

    QTest::mouseClick(view.viewport(), Qt::LeftButton, Qt::NoModifier, view.mapFromScene(scene.item(stock)->center()));
    editor = inlineNameEditor(scene);
    QVERIFY(editor);
    const int commands = controller.undoStack().count();
    QVERIFY(controller.document().model().findByName("Variable1"));
    editor->setText(QStringLiteral("Variable1"));
    QTest::keyClick(editor, Qt::Key_Return);
    QCOMPARE(inlineNameEditor(scene), editor);
    QCOMPARE(controller.undoStack().count(), commands);
    QCOMPARE(static_cast<const ModelElement *>(controller.document().find(stock))->displayName(), QString("Population"));
    editor->setText(QStringLiteral("Cancelled"));
    QTest::keyClick(editor, Qt::Key_Escape);
    QVERIFY(!inlineNameEditor(scene));
    QCOMPARE(static_cast<const ModelElement *>(controller.document().find(stock))->displayName(), QString("Population"));

    const QPoint flowText = view.mapFromScene(dynamic_cast<FlowItem *>(scene.item(flow))->labelRect().center());
    QTest::mouseClick(view.viewport(), Qt::LeftButton, Qt::NoModifier, flowText);
    QVERIFY(!inlineNameEditor(scene));
    QVERIFY(scene.item(flow)->isSelected());
    QTest::mouseClick(view.viewport(), Qt::LeftButton, Qt::NoModifier, flowText);
    editor = inlineNameEditor(scene);
    QVERIFY(editor);
    QCOMPARE(editor->text(), QStringLiteral("Flow1"));
    editor->setText(QStringLiteral("Infection"));
    QTest::keyClick(editor, Qt::Key_Return);
    QVERIFY(!inlineNameEditor(scene));
    QCOMPARE(static_cast<const ModelElement *>(controller.document().find(flow))->displayName(), QString("Infection"));
    controller.undoStack().undo();
    QCOMPARE(static_cast<const ModelElement *>(controller.document().find(flow))->displayName(), QString("Flow1"));
    controller.undoStack().redo();
    QCOMPARE(static_cast<const ModelElement *>(controller.document().find(flow))->displayName(), QString("Infection"));

    scene.clearSelection();
    scene.item(stock)->setSelected(true);
    const QPointF originalPosition = scene.item(stock)->pos();
    const QPoint dragText = view.mapFromScene(scene.item(stock)->center());
    QMouseEvent dragPress(QEvent::MouseButtonPress, dragText, view.viewport()->mapToGlobal(dragText),
        Qt::LeftButton, Qt::LeftButton, Qt::NoModifier);
    QApplication::sendEvent(view.viewport(), &dragPress);
    const QPoint dragEnd = dragText + QPoint(QApplication::startDragDistance() + 4, 0);
    QMouseEvent dragMove(QEvent::MouseMove, dragEnd, view.viewport()->mapToGlobal(dragEnd),
        Qt::NoButton, Qt::LeftButton, Qt::NoModifier);
    QApplication::sendEvent(view.viewport(), &dragMove);
    QMouseEvent dragRelease(QEvent::MouseButtonRelease, dragEnd, view.viewport()->mapToGlobal(dragEnd),
        Qt::LeftButton, Qt::NoButton, Qt::NoModifier);
    QApplication::sendEvent(view.viewport(), &dragRelease);
    QVERIFY(!inlineNameEditor(scene));
    QVERIFY(scene.item(stock)->pos() != originalPosition);
    controller.undoStack().undo();

    const QPoint settledText = view.mapFromScene(scene.item(stock)->center());
    QElapsedTimer longPressTime;
    longPressTime.start();
    QTest::mousePress(view.viewport(), Qt::LeftButton, Qt::NoModifier, settledText);
    QTest::qWait(QApplication::startDragTime() + 20);
    QVERIFY(longPressTime.elapsed() >= QApplication::startDragTime());
    QTest::mouseRelease(view.viewport(), Qt::LeftButton, Qt::NoModifier, settledText);
    QVERIFY(!inlineNameEditor(scene));

    const EntityId other = controller.document().findByName("Variable1")->id();
    scene.item(other)->setSelected(true);
    sendViewMouseMove(view, settledText);
    QTRY_COMPARE(view.viewport()->cursor().shape(), Qt::OpenHandCursor);
    QTest::mouseClick(view.viewport(), Qt::LeftButton, Qt::NoModifier, settledText);
    QVERIFY(!inlineNameEditor(scene));
}

void TestEditor::flowAndCommentInlineEditing()
{
    DocumentController controller;
    DiagramScene scene(&controller);
    const EntityId stock = controller.createVariable(ElementKind::Stock, QPointF(0.0, 0.0));
    const EntityId cloud = controller.createCloud(QPointF(400.0, 0.0));
    const EntityId flow = controller.createFlow(stock, cloud);
    controller.renameElement(flow, QStringLiteral("Rate"));
    const EntityId comment = controller.createComment(QStringLiteral("Original comment"), QPointF(200.0, 250.0));
    auto *flowItem = dynamic_cast<FlowItem *>(scene.item(flow));
    auto *commentItem = dynamic_cast<ViewObjectItem *>(scene.item(comment));
    QVERIFY(flowItem && commentItem);

    DiagramView view(&scene);
    view.resize(800, 600);
    view.centerOn(200.0, 100.0);
    view.show();
    QVERIFY(QTest::qWaitForWindowExposed(&view));

    flowItem->setSelected(true);
    QTest::mouseClick(view.viewport(), Qt::LeftButton, Qt::NoModifier,
        view.mapFromScene(flowItem->labelRect().center()));
    QLineEdit *nameEditor = inlineNameEditor(scene);
    QVERIFY(nameEditor);
    QCOMPARE(nameEditor->text(), QStringLiteral("Rate"));
    nameEditor->setText(QStringLiteral("Edited rate"));
    QTest::keyClick(nameEditor, Qt::Key_Return);
    QCOMPARE(controller.document().findByName("Edited rate")->id(), flow);

    QTest::mouseClick(view.viewport(), Qt::LeftButton, Qt::NoModifier,
        view.mapFromScene(flowItem->center()));
    QVERIFY(!inlineNameEditor(scene));

    scene.clearSelection();
    commentItem->setSelected(true);
    QTest::mouseClick(view.viewport(), Qt::LeftButton, Qt::NoModifier,
        view.mapFromScene(commentItem->center()));
    QLineEdit *commentEditor = nullptr;
    for (QGraphicsItem *candidate : scene.items()) {
        auto *proxy = qgraphicsitem_cast<QGraphicsProxyWidget *>(candidate);
        auto *editor = proxy ? qobject_cast<QLineEdit *>(proxy->widget()) : nullptr;
        if (editor && editor->objectName() == QStringLiteral("inlineCommentEditor"))
            commentEditor = editor;
    }
    QVERIFY(commentEditor);
    QCOMPARE(commentEditor->text(), QStringLiteral("Original comment"));
    commentEditor->setText(QStringLiteral("Edited comment"));
    QTest::keyClick(commentEditor, Qt::Key_Return);
    QCOMPARE(dynamic_cast<const Comment *>(controller.document().find(comment))->content(), QStringLiteral("Edited comment"));
    controller.undoStack().undo();
    QCOMPARE(dynamic_cast<const Comment *>(controller.document().find(comment))->content(), QStringLiteral("Original comment"));
    controller.undoStack().redo();
    QCOMPARE(dynamic_cast<const Comment *>(controller.document().find(comment))->content(), QStringLiteral("Edited comment"));
}

void TestEditor::namesAllowSpaces()
{
    MainWindow window;
    window.show();
    QVERIFY(QTest::qWaitForWindowExposed(&window));
    window.activateWindow();
    QApplication::processEvents();
    auto *controller = window.findChild<DocumentController *>();
    auto *scene = window.findChild<DiagramScene *>();
    const EntityId stock = controller->createVariable(ElementKind::Stock, QPointF());
    auto *view = window.findChild<DiagramView *>();
    QVERIFY(view);
    view->centerOn(scene->item(stock));
    const QPoint stockName = view->mapFromScene(scene->item(stock)->center());
    QTest::mouseClick(view->viewport(), Qt::LeftButton, Qt::NoModifier, stockName);
    QVERIFY(!inlineNameEditor(*scene));
    QTest::mouseClick(view->viewport(), Qt::LeftButton, Qt::NoModifier, stockName);
    auto *editor = inlineNameEditor(*scene);
    QVERIFY(editor);
    editor->setText("birth");
    editor->setCursorPosition(5);
    QVERIFY(editor->hasFocus());
    QTest::keyClick(window.windowHandle(), ' ');
    QCOMPARE(editor->text(), QStringLiteral("birth "));
    for (const char character : {'r', 'a', 't', 'e'})
        QTest::keyClick(window.windowHandle(), character);
    QTest::keyClick(window.windowHandle(), Qt::Key_Return);
    const ModelElement *renamed = controller->document().findByName("birth rate");
    QVERIFY(renamed);
    QCOMPARE(renamed->id(), stock);

    ModelElementEditorDialog dialog(controller, stock);
    auto *name = dialog.findChild<QLineEdit *>("nameEdit");
    QVERIFY(name);
    dialog.show();
    QApplication::processEvents();
    name->setText("birth");
    name->setCursorPosition(5);
    name->setFocus();
    QVERIFY(name->hasFocus());
    QTest::keyClick(name, ' ');
    QCOMPARE(name->text(), QStringLiteral("birth "));
    dialog.reject();

    view->centerOn(scene->item(stock));
    const QPoint pressed = view->mapFromScene(scene->item(stock)->center());
    const int scrollX = view->horizontalScrollBar()->value();
    const int scrollY = view->verticalScrollBar()->value();
    QTest::mousePress(view->viewport(), Qt::LeftButton, Qt::NoModifier, pressed);
    QTest::keyClick(window.windowHandle(), ' ');
    QTest::mouseMove(view->viewport(), pressed + QPoint(30.0, 20.0));
    QCOMPARE(view->horizontalScrollBar()->value(), scrollX);
    QCOMPARE(view->verticalScrollBar()->value(), scrollY);
    QTest::mouseRelease(view->viewport(), Qt::LeftButton, Qt::NoModifier, QPoint(-50, -50));
    QTest::keyRelease(window.windowHandle(), ' ');
}

void TestEditor::commentContentEditing()
{
    DocumentController controller;
    DiagramScene scene(&controller);
    const EntityId id = controller.createComment(QStringLiteral("Before"), QPointF());
    controller.setCommentContent(id, QStringLiteral("After"));
    QCOMPARE(static_cast<const Comment *>(controller.document().find(id))->content(), QString("After"));
    QCOMPARE(dynamic_cast<ViewObjectItem *>(scene.item(id))->text(), QStringLiteral("After"));
    controller.undoStack().undo();
    QCOMPARE(static_cast<const Comment *>(controller.document().find(id))->content(), QString("Before"));
    QCOMPARE(dynamic_cast<ViewObjectItem *>(scene.item(id))->text(), QStringLiteral("Before"));
    controller.undoStack().redo();
    QCOMPARE(static_cast<const Comment *>(controller.document().find(id))->content(), QString("After"));

    const EntityId dialogComment = controller.createComment(QStringLiteral("\u521D\u59CB\u6CE8\u91CA"), QPointF());
    DisplayPropertiesDialog dialog(&controller, dialogComment);
    auto *edit = dialog.findChild<QLineEdit *>(QStringLiteral("commentEdit"));
    auto *label = dialog.findChild<QLabel *>(QStringLiteral("contentLabel"));
    QVERIFY(edit && label);
    QCOMPARE(label->text(), QStringLiteral("Content"));
    QVERIFY(edit->isVisibleTo(&dialog));
    edit->setText(QStringLiteral("\u4FEE\u6539\u540E\u7684\u6CE8\u91CA"));
    dialog.accept();
    QCOMPARE(static_cast<const Comment *>(controller.document().find(dialogComment))->content(),
             QString("\u4FEE\u6539\u540E\u7684\u6CE8\u91CA"));
    QCOMPARE(dynamic_cast<ViewObjectItem *>(scene.item(dialogComment))->text(), QStringLiteral("\u4FEE\u6539\u540E\u7684\u6CE8\u91CA"));
    controller.undoStack().undo();
    QCOMPARE(static_cast<const Comment *>(controller.document().find(dialogComment))->content(),
             QString("\u521D\u59CB\u6CE8\u91CA"));
    QCOMPARE(dynamic_cast<ViewObjectItem *>(scene.item(dialogComment))->text(), QStringLiteral("\u521D\u59CB\u6CE8\u91CA"));
}

void TestEditor::formulaEditorDialog()
{
    DocumentController controller;
    DiagramScene scene(&controller);
    const EntityId stock = controller.createVariable(ElementKind::Stock, QPointF());
    ModelElementEditorDialog dialog(&controller, stock);
    auto *name = dialog.findChild<QLineEdit *>(QStringLiteral("nameEdit"));
    auto *equation = dialog.findChild<EquationEditor *>(QStringLiteral("equationEdit"));
    auto *unit = dialog.findChild<QLineEdit *>(QStringLiteral("unitEdit"));
    auto *comment = dialog.findChild<QLineEdit *>(QStringLiteral("commentEdit"));
    QVERIFY(name && equation && unit && comment);
    QCOMPARE(equation->minimumSizeHint().height(), 96);
    QCOMPARE(dialog.size(), QSize(600, 360).expandedTo(dialog.minimumSizeHint()));
    name->setText(QStringLiteral("Population"));
    equation->setText(QStringLiteral("100"));
    unit->setText(QStringLiteral("people"));
    comment->setText(QStringLiteral("Population stock"));
    const int commands = controller.undoStack().count();
    dialog.accept();
    QCOMPARE(dialog.result(), QDialog::Accepted);
    const auto *model = dynamic_cast<const Stock *>(controller.document().find(stock));
    QVERIFY(model);
    QCOMPARE(model->displayName(), QString("Population"));
    QCOMPARE(model->initialEquation(), QString("100"));
    QCOMPARE(model->unit(), QString("people"));
    QCOMPARE(model->comment(), QString("Population stock"));
    QCOMPARE(dynamic_cast<VariableItem *>(scene.item(stock))->name(), QString("Population"));
    QCOMPARE(controller.undoStack().count(), commands + 1);
    controller.undoStack().undo();
    QCOMPARE(model->displayName(), QString("Stock1"));
    QCOMPARE(model->initialEquation(), QString());
    QCOMPARE(model->unit(), QString());
    QCOMPARE(model->comment(), QString());
    controller.undoStack().redo();
    QCOMPARE(model->displayName(), QString("Population"));
    QCOMPARE(model->initialEquation(), QString("100"));
    QCOMPARE(model->unit(), QString("people"));
    QCOMPARE(model->comment(), QString("Population stock"));

    const EntityId other = controller.createVariable(ElementKind::Variable, QPointF(200.0, 0.0));
    ModelElementEditorDialog invalid(&controller, other);
    invalid.findChild<QLineEdit *>(QStringLiteral("nameEdit"))->setText(QStringLiteral("Population"));
    const int beforeInvalid = controller.undoStack().count();
    QTimer::singleShot(0, &invalid, []() {
        if (auto *warning = qobject_cast<QMessageBox *>(QApplication::activeModalWidget()))
            warning->accept();
    });
    invalid.accept();
    QCOMPARE(invalid.result(), QDialog::Rejected);
    QCOMPARE(controller.document().find(other)->kind(), ElementKind::Variable);
    QCOMPARE(static_cast<const ModelElement *>(controller.document().find(other))->displayName(), QString("Variable1"));
    QCOMPARE(controller.undoStack().count(), beforeInvalid);

    ModelElementEditorDialog cancelled(&controller, stock);
    cancelled.findChild<QLineEdit *>(QStringLiteral("nameEdit"))->setText(QStringLiteral("Cancelled"));
    cancelled.reject();
    QCOMPARE(model->displayName(), QString("Population"));

    ModelElementEditorDialog readOnly(&controller, stock);
    readOnly.setReadOnly(true);
    auto *buttons = readOnly.findChild<QDialogButtonBox *>();
    QVERIFY(buttons && !buttons->button(QDialogButtonBox::Ok)->isEnabled());
    QVERIFY(name && equation && unit && comment);
    QVERIFY(readOnly.findChild<QLineEdit *>(QStringLiteral("nameEdit"))->isReadOnly());
    QVERIFY(readOnly.findChild<EquationEditor *>(QStringLiteral("equationEdit"))->isReadOnly());
    QVERIFY(readOnly.findChild<QLineEdit *>(QStringLiteral("unitEdit"))->isReadOnly());
    QVERIFY(readOnly.findChild<QLineEdit *>(QStringLiteral("commentEdit"))->isReadOnly());
    const int beforeReadOnly = controller.undoStack().count();
    readOnly.findChild<QLineEdit *>(QStringLiteral("nameEdit"))->setText(QStringLiteral("Not applied"));
    readOnly.accept();
    QCOMPARE(readOnly.result(), QDialog::Rejected);
    QCOMPARE(model->displayName(), QString("Population"));
    QCOMPARE(controller.undoStack().count(), beforeReadOnly);

    DocumentController parameterController;
    const EntityId literal = parameterController.createVariable(ElementKind::Variable, QPointF());
    parameterController.setEquation(literal, "2");
    QVERIFY(parameterController.setModelParameter(literal, true));
    ModelElementEditorDialog cancelledRange(&parameterController, literal);
    cancelledRange.reject();
    const auto *cancelledRangeModel = static_cast<const ModelElement *>(parameterController.document().find(literal));
    QVERIFY(cancelledRangeModel->parameterRange());
    QCOMPARE(*cancelledRangeModel->parameterRange(), (SimulationRange {0.0, 4.0, 0.02}));
    ModelElementEditorDialog rangeDialog(&parameterController, literal);
    auto *tabs = rangeDialog.findChild<QTabWidget *>(QStringLiteral("formulaTabs"));
    auto *minimum = rangeDialog.findChild<NumericSpinBox *>(QStringLiteral("rangeMinimum"));
    auto *maximum = rangeDialog.findChild<NumericSpinBox *>(QStringLiteral("rangeMaximum"));
    auto *step = rangeDialog.findChild<NumericSpinBox *>(QStringLiteral("rangeStep"));
    QVERIFY(tabs && minimum && maximum && step);
    QCOMPARE(tabs->count(), 3);
    QCOMPARE(tabs->tabText(2), QStringLiteral("Simulation range"));
    QCOMPARE(minimum->text(), QStringLiteral("0"));
    QCOMPARE(maximum->text(), QStringLiteral("4"));
    QCOMPARE(step->text(), QStringLiteral("0.02"));
    minimum->setValue(0.0);
    maximum->setValue(10.0);
    step->setValue(0.5);
    QCOMPARE(minimum->text(), QStringLiteral("0"));
    QCOMPARE(maximum->text(), QStringLiteral("10"));
    QCOMPARE(step->text(), QStringLiteral("0.5"));
    rangeDialog.accept();
    const auto *parameterModel = static_cast<const ModelElement *>(parameterController.document().find(literal));
    QVERIFY(parameterModel->parameterRange());
    QCOMPARE(*parameterModel->parameterRange(), (SimulationRange {0.0, 10.0, 0.5}));
    rangeDialog.setReadOnly(true);
    QVERIFY(!minimum->isEnabled() && !maximum->isEnabled() && !step->isEnabled());
    rangeDialog.accept();
    QCOMPARE(rangeDialog.result(), QDialog::Rejected);

    Document completionDocument;
    const EntityId completionStock = completionDocument.createVariable(kDefaultViewId, ElementKind::Stock);
    const EntityId observedData = completionDocument.createVariable(kDefaultViewId, ElementKind::Data);
    completionDocument.rename(observedData, "Observed Data");
    const EntityId capacityLookup = completionDocument.createLookup(kDefaultViewId);
    completionDocument.rename(capacityLookup, "Capacity Table");
    MacroDefinitionData scale;
    scale.displayName = "Scale";
    scale.equations = {{"Scale", "1"}};
    QVERIFY(completionDocument.defineMacro(scale));
    DocumentController completionController;
    completionController.replaceDocument(std::move(completionDocument));
    ModelElementEditorDialog completionDialog(&completionController, completionStock);
    auto *completionEditor = completionDialog.findChild<EquationEditor *>(QStringLiteral("equationEdit"));
    auto *completer = completionEditor ? completionEditor->findChild<QCompleter *>() : nullptr;
    QVERIFY(completer);
    for (const QString &expected : {QStringLiteral("RANDOM 0 1"), QStringLiteral("RANDOM NORMAL"), QStringLiteral("Observed Data"),
             QStringLiteral("Capacity Table"), QStringLiteral("Scale")}) {
        bool found = false;
        for (int row = 0; row < completer->completionModel()->rowCount(); ++row)
            found = found || completer->completionModel()->index(row, 0).data().toString() == expected;
        QVERIFY2(found, qPrintable(expected));
    }

    ModelElementEditorDialog resized(&controller, stock);
    resized.resize(500, 300);
    resized.show();
    QApplication::processEvents();
    EquationEditor *resizedEquation = resized.findChild<EquationEditor *>(QStringLiteral("equationEdit"));
    QVERIFY(resizedEquation);
    const int initialHeight = resizedEquation->height();
    resized.resize(resized.size() + QSize(200, 200));
    QApplication::processEvents();
    QVERIFY(resizedEquation->height() > initialHeight);
    resized.close();
}

void TestEditor::definitionEditorDialogs()
{
    DocumentController controller;
    QTimer::singleShot(10000, &controller, []() {
        if (auto *dialog = qobject_cast<QDialog *>(QApplication::activeModalWidget())) {
            qWarning() << "Unexpected modal editor" << dialog->metaObject()->className();
            dialog->reject();
        }
    });
    const EntityId lookup = controller.createLookup(QPointF());
    controller.renameElement(lookup, "Demand");
    const int lookupCommands = controller.undoStack().count();
    ModelElementEditorDialog lookupDialog(&controller, lookup);
    lookupDialog.findChild<QLineEdit *>(QStringLiteral("nameEdit"))->setText(QStringLiteral("Demand Curve"));
    lookupDialog.findChild<QComboBox *>(QStringLiteral("lookupKind"))->setCurrentIndex(2);
    auto *lookupPoints = lookupDialog.findChild<QTableWidget *>(QStringLiteral("lookupPoints"));
    lookupPoints->item(1, 1)->setText(QStringLiteral("2"));
    lookupPoints->setRowCount(3);
    lookupPoints->setItem(2, 0, new QTableWidgetItem(QStringLiteral("2")));
    lookupPoints->setItem(2, 1, new QTableWidgetItem(QStringLiteral("2")));
    lookupDialog.accept();
    QCOMPARE(lookupDialog.result(), QDialog::Accepted);
    const auto *lookupModel = static_cast<const ModelElement *>(controller.document().find(lookup));
    QCOMPARE(lookupModel->displayName(), QStringLiteral("Demand Curve"));
    QCOMPARE(lookupModel->lookup()->kind(), LookupKind::Discrete);
    QCOMPARE(lookupModel->lookup()->y(), (QVector<double> {0.0, 2.0, 2.0}));
    QCOMPARE(controller.undoStack().count(), lookupCommands + 1);
    controller.undoStack().undo();
    QCOMPARE(static_cast<const ModelElement *>(controller.document().find(lookup))->displayName(), QStringLiteral("Demand"));
    ModelElementEditorDialog invalidLookup(&controller, lookup);
    invalidLookup.findChild<QComboBox *>(QStringLiteral("lookupKind"))->setCurrentIndex(2);
    QTimer::singleShot(0, &invalidLookup, []() {
        if (auto *warning = qobject_cast<QMessageBox *>(QApplication::activeModalWidget()))
            warning->accept();
    });
    invalidLookup.accept();
    QVERIFY(invalidLookup.result() != QDialog::Accepted);
    QCOMPARE(static_cast<const ModelElement *>(controller.document().find(lookup))->displayName(), QStringLiteral("Demand"));

    const EntityId data = controller.createVariable(ElementKind::Data, QPointF());
    controller.renameElement(data, "Observed");
    controller.setEquation(data, "1");
    ModelElementEditorDialog dataDialog(&controller, data);
    auto *dataTabs = dataDialog.findChild<QTabWidget *>(QStringLiteral("dataTabs"));
    dataTabs->setCurrentIndex(1);
    dataDialog.findChild<QComboBox *>(QStringLiteral("dataMode"))->setCurrentIndex(1);
    auto *dataPoints = dataDialog.findChild<QTableWidget *>(QStringLiteral("dataPoints"));
    dataPoints->setRowCount(2);
    for (int row = 0; row < 2; ++row) {
        dataPoints->setItem(row, 0, new QTableWidgetItem(QString::number(row)));
        dataPoints->setItem(row, 1, new QTableWidgetItem(row == 0 ? QStringLiteral("10") : QStringLiteral(":NA:")));
    }
    dataDialog.accept();
    QCOMPARE(dataDialog.result(), QDialog::Accepted);
    const auto *dataModel = dynamic_cast<const DataVariable *>(controller.document().find(data));
    QVERIFY(dataModel);
    QVERIFY(dataModel->equation().isEmpty());
    QCOMPARE(dataModel->interpolationMode(), DataInterpolationMode::HoldBackward);
    QCOMPARE(dataModel->rawSeries().size(), 2);
    QVERIFY(isMissingValue(std::get<double>(dataModel->rawSeries().values()[1])));
    controller.undoStack().undo();
    QCOMPARE(dataModel->equation(), QStringLiteral("1"));
    QVERIFY(dataModel->rawSeries().isEmpty());
    controller.undoStack().redo();
    QCOMPARE(dataModel->rawSeries().size(), 2);

    ModelElementEditorDialog invalidData(&controller, data);
    invalidData.findChild<QTabWidget *>(QStringLiteral("dataTabs"))->setCurrentIndex(1);
    auto *invalidPoints = invalidData.findChild<QTableWidget *>(QStringLiteral("dataPoints"));
    invalidPoints->setRowCount(1);
    invalidPoints->setItem(0, 0, new QTableWidgetItem(QStringLiteral("bad")));
    invalidPoints->setItem(0, 1, new QTableWidgetItem(QStringLiteral("1")));
    QTimer::singleShot(0, &invalidData, []() {
        if (auto *warning = qobject_cast<QMessageBox *>(QApplication::activeModalWidget()))
            warning->accept();
    });
    invalidData.accept();
    QVERIFY(invalidData.result() != QDialog::Accepted);
    QCOMPARE(dataModel->rawSeries().size(), 2);

    MacroEditorDialog macroDialog(&controller, MacroSignature {});
    macroDialog.findChild<EquationEditor *>(QStringLiteral("macroHeader"))->setText(QStringLiteral("Scale(x = 2)"));
    auto *macroBody = macroDialog.findChild<EquationEditor *>(QStringLiteral("macroBody"));
    macroBody->setText(QStringLiteral("Scale = x * 2\n"));
    auto *lineNumbers = macroBody->findChild<QWidget *>(QStringLiteral("lineNumberArea"));
    QVERIFY(lineNumbers && !lineNumbers->isHidden() && lineNumbers->width() > 0);
    QString macroError;
    const auto parsedMacro = macroDialog.data(&macroError);
    QVERIFY2(parsedMacro.has_value(), qPrintable(macroError));
    macroDialog.accept();
    QCOMPARE(macroDialog.result(), QDialog::Accepted);
    QVERIFY(controller.document().findMacro("Scale", 1));
    controller.undoStack().undo();
    QVERIFY(!controller.document().findMacro("Scale", 1));
    controller.undoStack().redo();
    const MacroSignature scaleSignature {"scale", 1, 1};

    MacroEditorDialog renameMacro(&controller, scaleSignature);
    renameMacro.findChild<EquationEditor *>(QStringLiteral("macroHeader"))->setText(QStringLiteral("Scaled(x = 2)"));
    renameMacro.findChild<EquationEditor *>(QStringLiteral("macroBody"))->setText(QStringLiteral("Scaled = x * 2\n"));
    renameMacro.accept();

    QVERIFY(!controller.document().findMacro("Scale", 1));
    QVERIFY(controller.document().findMacro("Scaled", 1));
    controller.undoStack().undo();
    QVERIFY(controller.document().findMacro("Scale", 1));
    controller.undoStack().redo();
    QVERIFY(controller.document().findMacro("Scaled", 1));
    MacroDefinitionData invalidUpdate = controller.document().findMacro("Scaled", 1)->data();
    invalidUpdate.equations.front().displayName = "Wrong";
    QVERIFY(!controller.setMacro(MacroSignature {"scaled", 1, 1}, invalidUpdate));
    QCOMPARE(controller.document().findMacro("Scaled", 1)->equations().front().displayName(), QStringLiteral("Scaled"));

    MacroEditorDialog invalidMacro(&controller, MacroSignature {});
    invalidMacro.findChild<EquationEditor *>(QStringLiteral("macroHeader"))->setText(QStringLiteral("Bad()"));
    invalidMacro.findChild<EquationEditor *>(QStringLiteral("macroBody"))->setText(QStringLiteral("Other = 1\n"));
    QTimer::singleShot(0, &invalidMacro, []() {
        if (auto *warning = qobject_cast<QMessageBox *>(QApplication::activeModalWidget()))
            warning->accept();
    });
    invalidMacro.accept();

    QVERIFY(invalidMacro.result() != QDialog::Accepted);
    QVERIFY(!controller.document().findMacro("Bad", 0));

    MacroEditorDialog cancelledMacro(&controller, MacroSignature {});
    cancelledMacro.findChild<EquationEditor *>(QStringLiteral("macroHeader"))->setText(QStringLiteral("Cancelled()"));
    cancelledMacro.reject();
    QVERIFY(!controller.document().findMacro("Cancelled", 0));

    MainWindow window;
    auto *windowController = window.findChild<DocumentController *>();
    auto *panel = window.findChild<ModelPanel *>();
    QVERIFY(windowController && panel);
    QTimer::singleShot(0, &window, []() {
        if (auto *dialog = qobject_cast<ModelElementEditorDialog *>(QApplication::activeModalWidget())) {
            dialog->findChild<QLineEdit *>(QStringLiteral("nameEdit"))->setText(QStringLiteral("Created Lookup"));
            dialog->accept();
        }
    });
    emit panel->lookupActivated(0);
    QVERIFY(windowController->document().model().findByName("Created Lookup"));
    const int createdLookupIndex = windowController->undoStack().index();
    windowController->undoStack().undo();
    QVERIFY(!windowController->document().model().findByName("Created Lookup"));
    QCOMPARE(windowController->undoStack().index(), createdLookupIndex - 1);

    QTimer::singleShot(0, &window, []() {
        if (auto *dialog = qobject_cast<ModelElementEditorDialog *>(QApplication::activeModalWidget()))
            dialog->reject();
    });
    emit panel->dataActivated(0);
    QVERIFY(!windowController->document().model().findByName("Data1"));

    QTimer::singleShot(0, &window, []() {
        if (auto *dialog = qobject_cast<MacroEditorDialog *>(QApplication::activeModalWidget()))
            dialog->accept();
    });
    emit panel->macroActivated(MacroSignature {});
    QVERIFY(windowController->document().findMacro("Macro1", 0));
}

void TestEditor::definitionTypeSwitching()
{
    DocumentController controller;
    const EntityId id = controller.createVariable(ElementKind::Variable, QPointF(23.0, 37.0));
    controller.renameElement(id, "Definition");
    controller.setEquation(id, "2 + 3");

    ModelElementEditorDialog dialog(&controller, id);
    dialog.resize(500, 300);
    dialog.show();
    QVERIFY(QTest::qWaitForWindowExposed(&dialog));
    auto *type = dialog.findChild<QComboBox *>(QStringLiteral("definitionType"));
    auto *editors = dialog.findChild<QStackedWidget *>(QStringLiteral("definitionEditors"));
    QVERIFY(type && editors);
    QCOMPARE(type->count(), 3);
    const QSize initialSize = dialog.size();
    type->setCurrentIndex(type->findData(static_cast<int>(ElementKind::Data)));
    QApplication::processEvents();
    QVERIFY(editors->currentWidget()->findChild<QTabWidget *>(QStringLiteral("dataTabs")));
    const QSize editorExtra = dialog.size() - editors->size();
    const QSize dataRecommended = editors->currentWidget()->minimumSizeHint() + editorExtra;
    QVERIFY(dialog.width() >= dataRecommended.width());
    QVERIFY(dialog.height() >= dataRecommended.height());
    QVERIFY(dialog.height() > initialSize.height());
    dialog.accept();
    QCOMPARE(dialog.result(), QDialog::Accepted);
    QVERIFY(dynamic_cast<const DataVariable *>(controller.document().find(id)));
    QCOMPARE(static_cast<const ModelElement *>(controller.document().find(id))->equation(), QStringLiteral("2 + 3"));
    QCOMPARE(controller.document().view(kDefaultViewId).position(id), Vec2({23.0, 37.0}));

    ModelElementEditorDialog lookupDialog(&controller, id);
    lookupDialog.show();
    type = lookupDialog.findChild<QComboBox *>(QStringLiteral("definitionType"));
    type->setCurrentIndex(type->findData(static_cast<int>(ElementKind::Lookup)));
    QApplication::processEvents();
    QVERIFY(lookupDialog.findChild<QComboBox *>(QStringLiteral("lookupKind")));
    QTimer::singleShot(0, &lookupDialog, []() {
        auto *prompt = qobject_cast<QMessageBox *>(QApplication::activeModalWidget());
        if (!prompt)
            return;
        for (QAbstractButton *button : prompt->buttons()) {
            if (button->text().contains(QStringLiteral("Switch and discard"))) {
                button->click();
                return;
            }
        }
    });
    lookupDialog.accept();
    QCOMPARE(lookupDialog.result(), QDialog::Accepted);
    QVERIFY(dynamic_cast<const Lookup *>(controller.document().find(id)));

    QTemporaryDir directory;
    QVERIFY(directory.isValid());
    const QString path = directory.filePath(QStringLiteral("definition.qds"));
    QString error;
    QVERIFY(qds::io::DocumentFile::save(path, controller.document(), qds::io::Workspace {}, &error));
    Document loaded;
    qds::io::Workspace workspace;
    QVERIFY(qds::io::DocumentFile::open(path, loaded, workspace, &error));
    QVERIFY(dynamic_cast<const Lookup *>(loaded.find(id)));
    QCOMPARE(loaded.view(kDefaultViewId).position(id), Vec2({23.0, 37.0}));

    ModelElementEditorDialog cancelDialog(&controller, id);
    cancelDialog.show();
    type = cancelDialog.findChild<QComboBox *>(QStringLiteral("definitionType"));
    type->setCurrentIndex(type->findData(static_cast<int>(ElementKind::Variable)));
    QTimer::singleShot(0, &cancelDialog, []() {
        auto *prompt = qobject_cast<QMessageBox *>(QApplication::activeModalWidget());
        if (prompt)
            prompt->button(QMessageBox::Cancel)->click();
    });
    cancelDialog.accept();
    QVERIFY(cancelDialog.result() != QDialog::Accepted);
    QVERIFY(dynamic_cast<const Lookup *>(controller.document().find(id)));
    cancelDialog.reject();

    const EntityId stock = controller.createVariable(ElementKind::Stock, QPointF());
    ModelElementEditorDialog stockDialog(&controller, stock);
    type = stockDialog.findChild<QComboBox *>(QStringLiteral("definitionType"));
    QCOMPARE(type->count(), 1);
    QVERIFY(!type->isEnabled());

    ModelElementEditorDialog readOnly(&controller, id);
    readOnly.setReadOnly(true);
    type = readOnly.findChild<QComboBox *>(QStringLiteral("definitionType"));
    QVERIFY(!type->isEnabled());
    QVERIFY(!readOnly.findChild<QDialogButtonBox *>()->button(QDialogButtonBox::Ok)->isEnabled());
}

void TestEditor::seriesTableContextAndDeletion()
{
    if (QGuiApplication::platformName() == QStringLiteral("offscreen"))
        QSKIP("Context menus require a real windowing environment");
    SeriesTableTestHarness table;
    table.setColumnCount(2);
    table.resize(500, 300);
    const auto reset = [&table]() {
        table.setRows({{"0a", "0b"}, {"1a", "1b"}, {"2a", "2b"}, {"3a", "3b"}});
    };
    reset();
    table.show();
    QVERIFY(QTest::qWaitForWindowExposed(&table));
    DeleteMenuOnShow menuTrigger;
    QApplication::instance()->installEventFilter(&menuTrigger);
    const auto deleteFromMenu = [&table, &menuTrigger](const QPoint &position) {
        menuTrigger.seen = false;
        QContextMenuEvent context(QContextMenuEvent::Mouse, position, table.mapToGlobal(position));
        table.contextMenuEvent(&context);
        QTRY_VERIFY(menuTrigger.seen);
    };

    QHeaderView *header = table.verticalHeader();
    const int headerY = header->sectionViewportPosition(1) + header->sectionSize(1) / 2;
    const QPoint headerPosition(header->viewport()->width() / 2, headerY);
    menuTrigger.seen = false;
    emit header->customContextMenuRequested(headerPosition);
    QTRY_VERIFY(menuTrigger.seen);
    QCOMPARE(table.rows(), (QVector<QStringList> {{"0a", "0b"}, {"2a", "2b"}, {"3a", "3b"}}));
    QCOMPARE(table.currentRow(), 1);
    QCOMPARE(table.currentColumn(), 0);
    QVERIFY(table.currentItem());
    QCOMPARE(table.currentItem()->text(), QStringLiteral("2a"));

    reset();
    table.selectionModel()->select(QItemSelection(table.model()->index(1, 0), table.model()->index(2, 1)),
        QItemSelectionModel::ClearAndSelect);
    table.setCurrentCell(1, 0, QItemSelectionModel::NoUpdate);
    deleteFromMenu(table.visualRect(table.model()->index(1, 0)).center());
    QCOMPARE(table.rows(), (QVector<QStringList> {{"0a", "0b"}, {"3a", "3b"}}));
    QCOMPARE(table.currentRow(), 1);
    QCOMPARE(table.currentColumn(), 0);
    QVERIFY(table.currentItem());
    QCOMPARE(table.currentItem()->text(), QStringLiteral("3a"));
}

void TestEditor::elementPropertyDialogActions()
{
    MainWindow window;
    window.resize(900, 700);
    window.show();
    QApplication::processEvents();
    DocumentController *controller = window.findChild<DocumentController *>();
    DiagramScene *scene = window.findChild<DiagramScene *>();
    DiagramView *view = window.findChild<DiagramView *>();
    QVERIFY(controller && scene && view);
    const EntityId stock = controller->createVariable(ElementKind::Stock, QPointF());
    scene->item(stock)->setSelected(true);
    QAction *formulaAction = window.findChild<QAction *>(QStringLiteral("formulaEditorAction"));
    QVERIFY(formulaAction && formulaAction->isEnabled());
    bool formulaShown = false;
    QTimer::singleShot(0, &window, [&window, &formulaShown]() {
        auto *dialog = qobject_cast<ModelElementEditorDialog *>(QApplication::activeModalWidget());
        if (!dialog)
            return;
        formulaShown = true;
        dialog->findChild<QLineEdit *>(QStringLiteral("nameEdit"))->setText(QStringLiteral("Population"));
        dialog->accept();
    });
    formulaAction->trigger();
    QVERIFY(formulaShown);
    QCOMPARE(static_cast<const ModelElement *>(controller->document().find(stock))->displayName(), QString("Population"));

    bool menuShown = false;
    bool displayShown = false;
    QTimer::singleShot(0, &window, [&window, &menuShown]() {
        auto *menu = qobject_cast<QMenu *>(QApplication::activePopupWidget());
        if (!menu)
            return;
        menuShown = true;
        for (QAction *action : menu->actions()) {
            if (action->text() == QStringLiteral("Display properties...")) {
                action->trigger();
                return;
            }
        }
    });
    QTimer::singleShot(0, &window, [&displayShown]() {
        auto *dialog = qobject_cast<DisplayPropertiesDialog *>(QApplication::activeModalWidget());
        if (!dialog)
            return;
        displayShown = true;
        dialog->findChild<QDoubleSpinBox *>(QStringLiteral("xPosition"))->setValue(150.0);
        dialog->findChild<QFontComboBox *>(QStringLiteral("fontCombo"))->setCurrentFont(QFont(QStringLiteral("Arial")));
        dialog->findChild<QSpinBox *>(QStringLiteral("fontSize"))->setValue(20);
        dialog->accept();
    });
    QGraphicsSceneContextMenuEvent context(QEvent::GraphicsSceneContextMenu);
    context.setScenePos(scene->item(stock)->center());
    const QPoint screen = view->viewport()->mapToGlobal(view->mapFromScene(scene->item(stock)->center()));
    context.setScreenPos(screen);
    QApplication::sendEvent(scene, &context);
    QVERIFY(menuShown && displayShown);
    QCOMPARE(controller->document().view(kDefaultViewId).position(stock), Vec2({150.0, 0.0}));
    QCOMPARE(controller->document().view(kDefaultViewId).fontStyle(stock), (FontStyle {"Arial", 20}));
}

void TestEditor::modelPanelDestruction()
{
    for (int iteration = 0; iteration < 100; ++iteration) {
        QPointer<DocumentController> controllerGuard;
        QPointer<DiagramScene> sceneGuard;
        {
            MainWindow window;
            window.show();
            auto *controller = window.findChild<DocumentController *>();
            auto *scene = window.findChild<DiagramScene *>();
            controllerGuard = controller;
            sceneGuard = scene;
            const EntityId stock = controller->createVariable(ElementKind::Stock, QPointF());
            const EntityId cloud = controller->createCloud(QPointF(300.0, 0.0));
            controller->createFlow(cloud, stock);
            scene->item(stock)->setSelected(true);
            QApplication::processEvents();
        }
        QVERIFY(controllerGuard.isNull());
        QVERIFY(sceneGuard.isNull());
    }
}

void TestEditor::controllerBeforeSceneDestruction()
{
    auto *controller = new DocumentController;
    auto *scene = new DiagramScene(controller);
    const EntityId stock = controller->createVariable(ElementKind::Stock, QPointF());
    const EntityId cloud = controller->createCloud(QPointF(300.0, 0.0));
    controller->createFlow(cloud, stock);
    auto *dialog = new ModelElementEditorDialog(controller, stock);
    auto *panel = new ModelPanel(controller);
    scene->item(stock)->setSelected(true);

    QObject observer;
    int selectionNotifications = 0;
    connect(scene, &QGraphicsScene::selectionChanged, &observer, [&selectionNotifications]() {
        ++selectionNotifications;
    });
    const int notificationsBeforeDestruction = selectionNotifications;
    QPointer<DocumentController> controllerGuard = controller;
    QPointer<DiagramScene> sceneGuard = scene;
    delete controller;
    QVERIFY(controllerGuard.isNull());
    dialog->accept();
    QCOMPARE(dialog->result(), QDialog::Rejected);
    QCOMPARE(panel->findChild<QTreeWidget *>(QStringLiteral("modelTree"))->topLevelItemCount(), 0);

    delete scene;
    QVERIFY(sceneGuard.isNull());
    QCOMPARE(selectionNotifications, notificationsBeforeDestruction);
    delete dialog;
    delete panel;
}

void TestEditor::sceneBeforeDependentsDestruction()
{
    auto *controller = new DocumentController;
    auto *scene = new DiagramScene(controller);
    const EntityId stock = controller->createVariable(ElementKind::Stock, QPointF());
    const EntityId auxiliary = controller->createVariable(ElementKind::Variable, QPointF(240.0, 0.0));
    const EntityId connector = controller->createConnector(stock, auxiliary);
    auto *dialog = new DisplayPropertiesDialog(controller, stock);
    auto *panel = new ModelPanel(controller);
    scene->item(connector)->setSelected(true);

    QObject observer;
    int selectionNotifications = 0;
    connect(scene, &QGraphicsScene::selectionChanged, &observer, [&selectionNotifications]() {
        ++selectionNotifications;
    });
    const int notificationsBeforeDestruction = selectionNotifications;
    QPointer<DiagramScene> sceneGuard = scene;
    delete scene;
    QVERIFY(sceneGuard.isNull());
    QCOMPARE(selectionNotifications, notificationsBeforeDestruction);
    dialog->findChild<QDoubleSpinBox *>(QStringLiteral("xPosition"))->setValue(100.0);
    dialog->accept();
    QCOMPARE(dialog->result(), QDialog::Accepted);
    QCOMPARE(controller->document().view(kDefaultViewId).position(stock), Vec2({100.0, 0.0}));
    QVERIFY(panel->findChild<QTreeWidget *>(QStringLiteral("modelTree"))->topLevelItemCount() > 0);

    delete dialog;
    delete panel;
    delete controller;
}

void TestEditor::routedItemEndpointDestruction()
{
    Document document;
    const EntityId sourceId = document.createVariable(kDefaultViewId, ElementKind::Stock, {0.0, 0.0});
    const EntityId targetId = document.createVariable(kDefaultViewId, ElementKind::Variable, {240.0, 0.0});
    const auto *sourceModel = static_cast<const ModelElement *>(document.find(sourceId));
    const auto *targetModel = static_cast<const ModelElement *>(document.find(targetId));
    auto *source = new VariableItem(*sourceModel, QPointF(0.0, 0.0));
    auto *target = new VariableItem(*targetModel, QPointF(240.0, 0.0));
    auto *arrow = new ArrowItem(100, source, target, Route {});
    QGraphicsScene scene;
    scene.addItem(source);
    scene.addItem(target);
    scene.addItem(arrow);

    QPointer<DiagramItem> sourceGuard = source;
    delete source;
    QVERIFY(sourceGuard.isNull());
    QVERIFY(arrow->from() == nullptr);
    QVERIFY(arrow->to() == target);
    QCOMPARE(arrow->lineStyle(), Qt::SolidLine);
    QVERIFY(!arrow->geometryPath().isEmpty());
    QVERIFY(!arrow->arrowHead().isEmpty());
    const QRectF bounds = arrow->boundingRect();
    QVERIFY(bounds.isValid());
    QVERIFY(std::isfinite(bounds.x()) && std::isfinite(bounds.y())
        && std::isfinite(bounds.width()) && std::isfinite(bounds.height()));

    QImage image(400, 300, QImage::Format_ARGB32);
    image.fill(Qt::transparent);
    QPainter painter(&image);
    scene.render(&painter, QRectF(0, 0, 400, 300), QRectF(-100.0, -100.0, 500.0, 300.0));
    painter.end();
    QVERIFY(!image.isNull());
}

void TestEditor::fontStyleUndoRedo()
{
    DocumentController controller;
    DiagramScene scene(&controller);
    const EntityId stock = controller.createVariable(ElementKind::Stock, QPointF());
    const EntityId comment = controller.createComment(QStringLiteral("Note"), QPointF(200.0, 0.0));
    DisplayPropertiesDialog stockDialog(&controller, stock);
    auto *fontCombo = stockDialog.findChild<QFontComboBox *>(QStringLiteral("fontCombo"));
    auto *fontSize = stockDialog.findChild<QSpinBox *>(QStringLiteral("fontSize"));
    QVERIFY(fontCombo && fontSize);
    fontCombo->setCurrentFont(QFont(QStringLiteral("Arial")));
    fontSize->setValue(18);
    stockDialog.findChild<QDoubleSpinBox *>(QStringLiteral("xPosition"))->setValue(120.0);
    stockDialog.findChild<QDoubleSpinBox *>(QStringLiteral("yPosition"))->setValue(80.0);
    stockDialog.accept();
    const FontStyle expected {"Arial", 18};
    QCOMPARE(controller.document().view(kDefaultViewId).fontStyle(stock), expected);
    QCOMPARE(controller.document().view(kDefaultViewId).position(stock), Vec2({120.0, 80.0}));
    QCOMPARE(scene.item(stock)->labelFont().family(), QStringLiteral("Arial"));
    QCOMPARE(scene.item(stock)->labelFont().pointSize(), 18);
    QCOMPARE(scene.item(stock)->pos(), QPointF(120.0, 80.0));
    controller.undoStack().undo();
    QCOMPARE(controller.document().view(kDefaultViewId).fontStyle(stock), FontStyle {});
    QCOMPARE(controller.document().view(kDefaultViewId).position(stock), Vec2({0.0, 0.0}));
    controller.undoStack().redo();
    QCOMPARE(controller.document().view(kDefaultViewId).fontStyle(stock), expected);
    QCOMPARE(controller.document().view(kDefaultViewId).position(stock), Vec2({120.0, 80.0}));

    const ClipboardData clipboard = controller.copyElements({stock});
    const QVector<EntityId> pasted = controller.pasteClipboard(clipboard, QPointF(100.0, 100.0));
    QCOMPARE(pasted.size(), std::size_t(1));
    QCOMPARE(controller.document().view(kDefaultViewId).fontStyle(pasted.front()), expected);
    QCOMPARE(scene.item(pasted.front())->labelFont().pointSize(), 18);
    controller.undoStack().undo();

    DisplayPropertiesDialog commentDialog(&controller, comment);
    auto *commentFontCombo = commentDialog.findChild<QFontComboBox *>(QStringLiteral("fontCombo"));
    auto *commentFontSize = commentDialog.findChild<QSpinBox *>(QStringLiteral("fontSize"));
    commentFontCombo->setCurrentFont(QFont(QStringLiteral("Times New Roman")));
    commentFontSize->setValue(16);
    commentDialog.findChild<QLineEdit *>(QStringLiteral("commentEdit"))->setText(QStringLiteral("Updated"));
    commentDialog.accept();
    const FontStyle commentFont {"Times New Roman", 16};
    QCOMPARE(controller.document().view(kDefaultViewId).fontStyle(comment), commentFont);
    QCOMPARE(static_cast<const Comment *>(controller.document().find(comment))->content(), QString("Updated"));
    QCOMPARE(scene.item(comment)->labelFont().family(), QStringLiteral("Times New Roman"));
    QCOMPARE(scene.item(comment)->labelFont().pointSize(), 16);
    controller.undoStack().undo();
    QCOMPARE(controller.document().view(kDefaultViewId).fontStyle(comment), FontStyle {});
    QCOMPARE(static_cast<const Comment *>(controller.document().find(comment))->content(), QString("Note"));
    controller.undoStack().redo();
    QCOMPARE(controller.document().view(kDefaultViewId).fontStyle(comment), commentFont);
    QCOMPARE(static_cast<const Comment *>(controller.document().find(comment))->content(), QString("Updated"));
}

void TestEditor::moveUndoRedo()
{
    DocumentController controller;
    DiagramScene scene(&controller);
    const EntityId first = controller.createVariable(ElementKind::Stock, QPointF(0.0, 0.0));
    const EntityId second = controller.createVariable(ElementKind::Variable, QPointF(10.0, 10.0));
    controller.moveElements({{first, QPointF(50.0, 60.0)}, {second, QPointF(70.0, 80.0)}});
    QCOMPARE(scene.item(first)->pos(), QPointF(50.0, 60.0));
    QCOMPARE(scene.item(second)->pos(), QPointF(70.0, 80.0));
    controller.undoStack().undo();
    QCOMPARE(scene.item(first)->pos(), QPointF(0.0, 0.0));
    QCOMPARE(scene.item(second)->pos(), QPointF(10.0, 10.0));
    controller.undoStack().redo();
    QCOMPARE(scene.item(first)->pos(), QPointF(50.0, 60.0));
}

void TestEditor::undoRedoCanvasRepaint()
{
    DocumentController controller;
    DiagramScene scene(&controller);
    scene.setGridVisible(false);
    const EntityId sourceStock = controller.createVariable(ElementKind::Stock, QPointF());
    const EntityId oldTarget = controller.createVariable(ElementKind::Stock, QPointF(400.0, 0.0));
    const EntityId newTarget = controller.createVariable(ElementKind::Stock, QPointF(400.0, 400.0));
    const EntityId flow = controller.createFlow(sourceStock, oldTarget);
    const EntityId auxiliary = controller.createVariable(ElementKind::Variable, QPointF(200.0, 300.0));
    controller.createConnector(auxiliary, flow);
    scene.item(auxiliary)->setSelected(true);
    DiagramView view(&scene);
    view.resize(900, 800);
    view.centerOn(QPointF(100.0, 150.0));
    view.show();
    QVERIFY(QTest::qWaitForWindowExposed(&view));
    QTest::qWait(20);
    const QImage initial = view.grab().toImage();

    controller.moveElements({{auxiliary, QPointF(200.0, 600.0)}});
    QTest::qWait(20);
    controller.undoStack().undo();
    QTest::qWait(20);
    QCOMPARE(view.grab().toImage(), initial);
    controller.undoStack().redo();
    QTest::qWait(20);
    controller.undoStack().undo();
    QTest::qWait(20);
    QCOMPARE(view.grab().toImage(), initial);

    QVERIFY(controller.reconnectFlow(flow, sourceStock, newTarget));
    QTest::qWait(20);
    controller.undoStack().undo();
    QTest::qWait(20);
    QCOMPARE(view.grab().toImage(), initial);
    controller.undoStack().redo();
    QTest::qWait(20);
    controller.undoStack().undo();
    QTest::qWait(20);
    QCOMPARE(view.grab().toImage(), initial);

    controller.removeElements({sourceStock});
    QTest::qWait(20);
    controller.undoStack().undo();
    QTest::qWait(20);
    QCOMPARE(view.grab().toImage(), initial);
    controller.undoStack().redo();
    QTest::qWait(20);
    controller.undoStack().undo();
    QTest::qWait(20);
    QCOMPARE(view.grab().toImage(), initial);
}

void TestEditor::directConnectorMoveUndoRepaint()
{
    DocumentController controller;
    DiagramScene scene(&controller);
    scene.setGridVisible(false);
    const EntityId stock = controller.createVariable(ElementKind::Stock, QPointF());
    const EntityId auxiliary = controller.createVariable(ElementKind::Variable, QPointF(200.0, 300.0));
    controller.createConnector(stock, auxiliary);
    DiagramItem *auxiliaryItem = scene.item(auxiliary);
    auxiliaryItem->setSelected(true);
    DiagramView view(&scene);
    view.resize(900, 800);
    view.centerOn(QPointF(100.0, 150.0));
    view.show();
    QVERIFY(QTest::qWaitForWindowExposed(&view));
    QTest::qWait(20);
    const QImage initial = view.grab().toImage();
    auto sendMouse = [&view](QEvent::Type type, const QPoint &point, Qt::MouseButton button, Qt::MouseButtons buttons) {
        QMouseEvent event(type, point, view.viewport()->mapToGlobal(point), button, buttons, Qt::NoModifier);
        QApplication::sendEvent(view.viewport(), &event);
    };
    sendMouse(QEvent::MouseButtonPress, view.mapFromScene(auxiliaryItem->center()), Qt::LeftButton, Qt::LeftButton);
    sendMouse(QEvent::MouseMove, view.mapFromScene(QPointF(200.0, 600.0)), Qt::NoButton, Qt::LeftButton);
    sendMouse(QEvent::MouseButtonRelease, view.mapFromScene(QPointF(200.0, 600.0)), Qt::LeftButton, Qt::NoButton);
    QTest::qWait(20);
    controller.undoStack().undo();
    QTest::qWait(20);
    QCOMPARE(view.grab().toImage(), initial);
    controller.undoStack().redo();
    QTest::qWait(20);
    controller.undoStack().undo();
    QTest::qWait(20);
    QCOMPARE(view.grab().toImage(), initial);
}

void TestEditor::multipleFlowConnectorsMoveUndoRepaint()
{
    Document document;
    qds::io::Workspace workspace;
    QString error;
    QVERIFY2(qds::io::DocumentFile::open(QStringLiteral(QDS_MOVE_UNDO_QDS_PATH), document, workspace, &error), qPrintable(error));
    MainWindow window;
    DocumentController &controller = *window.findChild<DocumentController *>();
    DiagramScene &scene = *window.findChild<DiagramScene *>();
    controller.replaceDocument(std::move(document));
    const ModelElement *contact = controller.document().findByName("contact_infectivity");
    const ModelElement *succumbing = controller.document().findByName("succumbing");
    QVERIFY(contact && succumbing);
    ArrowItem *contactArrow = nullptr;
    for (const ViewElement *element : controller.document().view(kDefaultViewId).elements()) {
        if (element->kind() != ElementKind::Connector)
            continue;
        const auto &connector = static_cast<const Connector &>(*element);
        if (connector.from() == contact->id() && connector.to() == succumbing->id())
            contactArrow = dynamic_cast<ArrowItem *>(scene.item(connector.id()));
    }
    QVERIFY(contactArrow);
    DiagramItem *contactItem = scene.item(contact->id());
    contactItem->setSelected(true);
    DiagramView &view = *window.findChild<DiagramView *>();
    const QList<QDockWidget *> docks = window.findChildren<QDockWidget *>();
    for (QDockWidget *dock : docks)
        dock->hide();
    window.resize(1000, 800);
    view.scale(0.66, 0.66);
    view.centerOn(scene.itemsBoundingRect().center());
    window.show();
    QVERIFY(QTest::qWaitForWindowExposed(&window));
    QTest::qWait(20);
    const QImage initial = viewportImage(view);
    const QPointF initialPosition = contactItem->pos();
    auto sendMouse = [&view](QEvent::Type type, const QPoint &point, Qt::MouseButton button, Qt::MouseButtons buttons) {
        QMouseEvent event(type, point, view.viewport()->mapToGlobal(point), button, buttons, Qt::NoModifier);
        QApplication::sendEvent(view.viewport(), &event);
    };
    const QPointF destination = contactItem->center() + QPointF(0.0, 400.0);
    sendMouse(QEvent::MouseButtonPress, view.mapFromScene(contactItem->center()), Qt::LeftButton, Qt::LeftButton);
    for (int step = 1; step <= 4; ++step) {
        sendMouse(QEvent::MouseMove, view.mapFromScene(initialPosition + QPointF(0.0, step * 100.0)), Qt::NoButton, Qt::LeftButton);
        QTest::qWait(5);
    }
    sendMouse(QEvent::MouseButtonRelease, view.mapFromScene(destination), Qt::LeftButton, Qt::NoButton);
    QVERIFY(contactItem->pos().y() > initialPosition.y() + 300.0);
    const QRectF movedArrowPaintBounds = contactArrow->geometryPath().boundingRect().adjusted(-4.0, -4.0, 4.0, 4.0);
    PaintRegionRecorder recorder;
    view.viewport()->installEventFilter(&recorder);
    QTest::qWait(20);
    controller.undoStack().undo();
    QTest::qWait(20);
    QCOMPARE(viewportImage(view), initial);
    if (QGuiApplication::platformName() == QStringLiteral("windows")) {
        const QRect movedViewBounds = view.mapFromScene(movedArrowPaintBounds).boundingRect();
        QVERIFY2(recorder.region.contains(movedViewBounds),
            qPrintable(QStringLiteral("moved=%1,%2 %3x%4 viewport=%5x%6")
                .arg(movedViewBounds.x()).arg(movedViewBounds.y()).arg(movedViewBounds.width()).arg(movedViewBounds.height())
                .arg(view.viewport()->width()).arg(view.viewport()->height())));
    }
}

void TestEditor::flowAndCascadeRestore()
{
    DocumentController controller;
    DiagramScene scene(&controller);
    const EntityId stock = controller.createVariable(ElementKind::Stock, QPointF(0.0, 0.0));
    const EntityId cloud = controller.createCloud(QPointF(200.0, 0.0));
    const EntityId flow = controller.createFlow(stock, cloud);
    QVERIFY(dynamic_cast<FlowItem *>(scene.item(flow)));
    controller.removeElements({stock});
    QVERIFY(scene.item(stock) == nullptr);
    QVERIFY(scene.item(flow) == nullptr);
    controller.undoStack().undo();
    QVERIFY(scene.item(stock));
    QVERIFY(dynamic_cast<FlowItem *>(scene.item(flow)));
    QCOMPARE(static_cast<const Flow *>(controller.document().find(flow))->endpoints().from, stock);
    controller.undoStack().redo();
    QVERIFY(scene.item(flow) == nullptr);
}

void TestEditor::routeUndoRedo()
{
    DocumentController controller;
    DiagramScene scene(&controller);
    const EntityId stock = controller.createVariable(ElementKind::Stock, QPointF());
    const EntityId auxiliary = controller.createVariable(ElementKind::Variable, QPointF(100.0, 0.0));
    const EntityId id = controller.createConnector(stock, auxiliary);
    const Route defaultRoute = defaultConnectorRoute();
    Route route;
    route.manual = true;
    route.controlPoints = {{0.5, 50.0}};
    controller.setRoute(id, route);
    QCOMPARE(controller.document().view(kDefaultViewId).route(id), route);
    controller.undoStack().undo();
    QCOMPARE(controller.document().view(kDefaultViewId).route(id), defaultRoute);
    controller.undoStack().redo();
    QCOMPARE(controller.document().view(kDefaultViewId).route(id), route);
}

void TestEditor::replaceDocumentResetsScene()
{
    DocumentController controller;
    DiagramScene scene(&controller);
    ModelPanel panel(&controller);
    const EntityId stock = controller.createVariable(ElementKind::Stock, QPointF());
    const EntityId auxiliary = controller.createVariable(ElementKind::Variable, QPointF(240.0, 0.0));
    const EntityId oldConnector = controller.createConnector(stock, auxiliary);
    scene.item(oldConnector)->setSelected(true);
    Document replacement;
    const EntityId id = replacement.createVariable(kDefaultViewId, ElementKind::Variable, {30.0, 40.0});
    controller.replaceDocument(std::move(replacement));
    QCOMPARE(scene.sceneLayerCount(), 1);
    QVERIFY(!scene.item(auxiliary));
    QVERIFY(!scene.item(oldConnector));
    QVERIFY(scene.item(id));
    const QTreeWidget *modelTree = panel.findChild<QTreeWidget *>(QStringLiteral("modelTree"));
    int visibleCategories = 0;
    for (int index = 0; index < modelTree->topLevelItemCount(); ++index)
        visibleCategories += modelTree->topLevelItem(index)->isHidden() ? 0 : 1;
    QCOMPARE(visibleCategories, 1);
    QCOMPARE(controller.undoStack().count(), 0);
    QVERIFY(controller.undoStack().isClean());

    const EntityId newAuxiliary = controller.createVariable(ElementKind::Variable, QPointF(300.0, 40.0));
    const EntityId newConnector = controller.createConnector(id, newAuxiliary);
    scene.item(newConnector)->setSelected(true);
    QApplication::processEvents();
    QVERIFY(!scene.renderImage().isNull());
}

void TestEditor::missingViewImportProjectsAllVariables()
{
    QTemporaryDir directory;
    const QString path = directory.filePath(QStringLiteral("without-view.xmile"));
    QFile file(path);
    QVERIFY(file.open(QIODevice::WriteOnly));
    file.write("<xmile version=\"1.1\"><model><variables>"
               "<stock name=\"S\"><eqn>10</eqn></stock>"
               "<flow name=\"F\"><eqn>1</eqn></flow>"
               "<aux name=\"A\"><eqn>F * 2</eqn></aux>"
               "</variables></model></xmile>");
    file.close();
    Document loaded;
    qds::io::Workspace workspace;
    QString error;
    QVERIFY2(qds::io::DocumentFile::open(path, loaded, workspace, &error), qPrintable(error));

    DocumentController controller;
    DiagramScene scene(&controller);
    controller.replaceDocument(std::move(loaded));
    int modelCount = 0;
    for (const ModelElement &element : controller.document().model().elements()) {
        ++modelCount;
        QVERIFY2(scene.item(element.id()), qPrintable((element.displayName())));
        if (element.kind() == ElementKind::Flow) {
            const auto *item = dynamic_cast<FlowItem *>(scene.item(element.id()));
            QVERIFY(item && item->from() && item->to());
        }
    }
    QCOMPARE(modelCount, 3);
}

void TestEditor::connectorValidation()
{
    DocumentController controller;
    DiagramScene scene(&controller);
    const EntityId stock = controller.createVariable(ElementKind::Stock, QPointF());
    const EntityId auxiliary = controller.createVariable(ElementKind::Variable, QPointF(100.0, 0.0));
    const EntityId cloud = controller.createCloud(QPointF(200.0, 0.0));
    QCOMPARE(controller.createConnector(cloud, auxiliary), EntityId(0));
    const auto beforeInvalidFlow = std::distance(controller.document().elements().begin(), controller.document().elements().end());
    QCOMPARE(controller.createFlow(auxiliary, 0, std::nullopt, QPointF(400.0, 0.0)), EntityId(0));
    QCOMPARE(std::distance(controller.document().elements().begin(), controller.document().elements().end()), beforeInvalidFlow);
    QVERIFY(controller.document().find(auxiliary));
    const EntityId information = controller.createConnector(stock, auxiliary);
    QVERIFY(information != 0);
    QCOMPARE(controller.createConnector(stock, auxiliary, ConnectorPolarity::Positive), information);
    const auto *informationDefinition = dynamic_cast<const Connector *>(controller.document().find(information));
    QVERIFY(informationDefinition && informationDefinition->polarity() == ConnectorPolarity::Positive);
    auto *arrow = dynamic_cast<ArrowItem *>(scene.item(information));
    QVERIFY(arrow);
    QCOMPARE(arrow->linePaths().size(), 1);
    QCOMPARE(arrow->lineStyle(), Qt::SolidLine);

    const EntityId comment = controller.createComment(QStringLiteral("Note"), QPointF(100.0, 100.0));
    const EntityId otherComment = controller.createComment(QStringLiteral("Note"), QPointF(200.0, 100.0));
    const EntityId annotation = controller.createConnector(comment, stock);
    QCOMPARE(annotation, EntityId(0));
    QVERIFY(!scene.item(annotation));
    QCOMPARE(controller.createConnector(comment, otherComment), EntityId(0));
}

void TestEditor::connectionDeleteUndo()
{
    TestSettingsScope settingsScope;
    saveCanvasDeleteAction(CanvasDeleteAction::RemoveFromView);
    DocumentController controller;
    DiagramScene scene(&controller);
    const EntityId stock = controller.createVariable(ElementKind::Stock, QPointF());
    const EntityId auxiliary = controller.createVariable(ElementKind::Variable, QPointF(100.0, 0.0));
    const EntityId id = controller.createConnector(stock, auxiliary);
    scene.item(id)->setSelected(true);
    scene.removeSelected();
    QVERIFY(scene.item(id) == nullptr);
    controller.undoStack().undo();
    QVERIFY(scene.item(id));
}

void TestEditor::layoutOperations()
{
    DocumentController controller;
    DiagramScene scene(&controller);
    const EntityId first = controller.createVariable(ElementKind::Stock, QPointF(0.0, 0.0));
    const EntityId second = controller.createVariable(ElementKind::Stock, QPointF(50.0, 50.0));
    const EntityId third = controller.createVariable(ElementKind::Stock, QPointF(100.0, 100.0));
    scene.item(first)->setSelected(true);
    scene.item(second)->setSelected(true);
    scene.item(third)->setSelected(true);
    scene.alignSelected(Qt::AlignLeft);
    QCOMPARE(scene.item(first)->pos().x(), 0.0);
    QCOMPARE(scene.item(second)->pos().x(), 0.0);
    QCOMPARE(scene.item(third)->pos().x(), 0.0);
    controller.undoStack().undo();
    QCOMPARE(scene.item(third)->pos(), QPointF(100.0, 100.0));
    scene.distributeSelected(false);
    QCOMPARE(scene.item(second)->pos().y(), 50.0);
    scene.selectAllItems();
    QVERIFY(scene.selectedItems().size() >= 3);
}

void TestEditor::gridAndSceneBounds()
{
    DocumentController controller;
    DiagramScene scene(&controller);
    QCOMPARE(scene.snapPoint(QPointF(23.0, 37.0)), QPointF(20.0, 40.0));
    scene.setSnapEnabled(false);
    QCOMPARE(scene.snapPoint(QPointF(23.0, 37.0)), QPointF(23.0, 37.0));
    const EntityId id = controller.createVariable(ElementKind::Stock, QPointF(5000.0, 5000.0));
    QVERIFY(scene.sceneRect().contains(scene.item(id)->sceneBoundingRect()));
}

void TestEditor::viewOperations()
{
    DocumentController controller;
    DiagramScene scene(&controller);
    const EntityId stock = controller.createVariable(ElementKind::Stock, QPointF(100.0, 100.0));
    DiagramView view(&scene);
    view.zoomIn();
    QVERIFY(view.transform().m11() > 1.0);
    view.resetZoom();
    QCOMPARE(view.transform().m11(), 1.0);
    view.fitAll();
    QVERIFY(view.transform().m11() > 0.0);

    view.resize(640, 480);
    view.show();
    QVERIFY(QTest::qWaitForWindowExposed(&view));
    view.resetZoom();
    view.centerOn(scene.item(stock)->center());
    view.setFocus();
    QTest::keyPress(&view, Qt::Key_Space);
    QVERIFY(scene.spacePressed());
    const QPoint pressed = view.viewport()->rect().center();
    const int scrollX = view.horizontalScrollBar()->value();
    const int scrollY = view.verticalScrollBar()->value();
    QMouseEvent panPress(QEvent::MouseButtonPress, pressed, view.viewport()->mapToGlobal(pressed),
                         Qt::LeftButton, Qt::LeftButton, Qt::NoModifier);
    QApplication::sendEvent(view.viewport(), &panPress);
    QVERIFY(scene.spacePressed());
    const QPoint moved = pressed + QPoint(40, 30);
    QMouseEvent panMove(QEvent::MouseMove, moved, view.viewport()->mapToGlobal(moved),
                        Qt::NoButton, Qt::LeftButton, Qt::NoModifier);
    QApplication::sendEvent(view.viewport(), &panMove);
    QVERIFY(view.horizontalScrollBar()->value() != scrollX);
    QVERIFY(view.verticalScrollBar()->value() != scrollY);
    QMouseEvent panRelease(QEvent::MouseButtonRelease, moved, view.viewport()->mapToGlobal(moved),
                           Qt::LeftButton, Qt::NoButton, Qt::NoModifier);
    QApplication::sendEvent(view.viewport(), &panRelease);
    QTest::keyRelease(&view, Qt::Key_Space);
    QVERIFY(!scene.spacePressed());

    QTest::keyPress(&view, Qt::Key_Space);
    QVERIFY(scene.spacePressed());
    QFocusEvent focusOut(QEvent::FocusOut, Qt::ActiveWindowFocusReason);
    QApplication::sendEvent(&view, &focusOut);
    QVERIFY(!scene.spacePressed());
    QTest::keyPress(&view, Qt::Key_Space);
    QVERIFY(scene.spacePressed());
    QFocusEvent focusIn(QEvent::FocusIn, Qt::ActiveWindowFocusReason);
    QApplication::sendEvent(&view, &focusIn);
    QVERIFY(!scene.spacePressed());
    QTest::keyRelease(&view, Qt::Key_Space);
}

void TestEditor::cloudShapeAndBoundary()
{
    DocumentController controller;
    DiagramScene scene(&controller);
    const EntityId stock = controller.createVariable(ElementKind::Stock, QPointF(-240.0, 0.0));
    const EntityId cloudId = controller.createCloud(QPointF());
    auto *cloud = dynamic_cast<ViewObjectItem *>(scene.item(cloudId));
    QVERIFY(cloud);
    const QPainterPath outline = cloud->shape();
    QVERIFY(outline.elementCount() > 2);
    QPainterPath unscaled;
    unscaled.moveTo(-35.0, 12.0);
    unscaled.cubicTo(-48.0, 12.0, -50.0, -4.0, -39.0, -10.0);
    unscaled.cubicTo(-40.0, -24.0, -20.0, -28.0, -10.0, -17.0);
    unscaled.cubicTo(0.0, -30.0, 20.0, -26.0, 25.0, -14.0);
    unscaled.cubicTo(41.0, -20.0, 52.0, -5.0, 43.0, 6.0);
    unscaled.cubicTo(48.0, 20.0, 25.0, 27.0, 12.0, 19.0);
    unscaled.cubicTo(-5.0, 28.0, -30.0, 25.0, -35.0, 12.0);
    unscaled.closeSubpath();
    QCOMPARE(outline.elementCount(), unscaled.elementCount());
    for (int index = 0; index < outline.elementCount(); ++index) {
        const auto actual = outline.elementAt(index);
        const auto original = unscaled.elementAt(index);
        QCOMPARE(actual.type, original.type);
        QVERIFY(std::abs(actual.x - original.x * 0.4) < 1e-9);
        QVERIFY(std::abs(actual.y - original.y * 0.4) < 1e-9);
    }
    QVERIFY(cloud->boundingRect().width() < 50.0);
    QVERIFY(outline.contains(QPointF()));
    QVERIFY(outline.contains(QPointF(-15.0, 0.0)));
    QVERIFY(!outline.contains(QPointF(-45.0, 0.0)));
    const QList<QPolygonF> polygons = outline.toSubpathPolygons();
    QCOMPARE(polygons.size(), 1);
    QVERIFY(polygons.front().size() > 8);
    QCOMPARE(polygons.front().first(), polygons.front().last());

    const QRectF cloudNameRect(-60.0, 28.0, 120.0, 24.0);
    QPolygonF namePolygon;
    namePolygon << cloudNameRect.topLeft() << cloudNameRect.topRight() << cloudNameRect.bottomRight()
                << cloudNameRect.bottomLeft() << cloudNameRect.topLeft();
    QList<QPolygonF> boundaryPolygons = polygons;
    boundaryPolygons.append(namePolygon);

    for (const QPointF &target : {QPointF(300.0, 0.0), QPointF(0.0, 300.0), QPointF(-300.0, 0.0),
                                  QPointF(0.0, -300.0), QPointF(240.0, 180.0), QPointF(-240.0, 180.0),
                                  QPointF(240.0, -180.0), QPointF(-240.0, -180.0)}) {
        const QPointF boundary = cloud->boundaryPointToward(target) - cloud->center();
        double nearest = std::numeric_limits<double>::max();
        for (const QPolygonF &boundaryPolygon : boundaryPolygons) {
            for (int index = 1; index < boundaryPolygon.size(); ++index) {
                const QPointF start = boundaryPolygon[index - 1];
                const QPointF segment = boundaryPolygon[index] - start;
                const double lengthSquared = QPointF::dotProduct(segment, segment);
                if (lengthSquared < 1e-12)
                    continue;
                const double ratio = std::clamp(QPointF::dotProduct(boundary - start, segment) / lengthSquared, 0.0, 1.0);
                nearest = std::min(nearest, QLineF(boundary, start + ratio * segment).length());
            }
        }
        QVERIFY2(nearest < 0.75, qPrintable(QStringLiteral("target=%1,%2 nearest=%3")
            .arg(target.x()).arg(target.y()).arg(nearest)));
        QVERIFY(std::abs(target.x() * boundary.y() - target.y() * boundary.x()) < 1e-6);
    }

    const EntityId flow = controller.createFlow(stock, cloudId);
    const QPainterPath flowPath = dynamic_cast<FlowItem *>(scene.item(flow))->geometryPath();
    QVERIFY(QLineF(flowPath.pointAtPercent(1.0), cloud->boundaryPointToward(scene.item(stock)->center())).length() < 0.75);
    const QImage rendered = scene.renderImage();
    QVERIFY(!rendered.isNull());
}

void TestEditor::connectorLabelClipping()
{
    DocumentController controller;
    DiagramScene scene(&controller);

    const auto pathStaysOutOf = [](const QPainterPath &path, const QRectF &area) {
        const QRectF inset = area.adjusted(0.5, 0.5, -0.5, -0.5);
        constexpr int samples = 200;
        for (int index = 0; index <= samples; ++index) {
            if (inset.contains(path.pointAtPercent(static_cast<double>(index) / samples)))
                return false;
        }
        return true;
    };

    const EntityId stockA = controller.createVariable(ElementKind::Stock, QPointF(0.0, -200.0));
    const EntityId stockB = controller.createVariable(ElementKind::Stock, QPointF(0.0, 200.0));
    const EntityId flow = controller.createFlow(stockA, stockB);
    auto *flowItem = dynamic_cast<FlowItem *>(scene.item(flow));
    QVERIFY(flowItem);
    const QRectF flowLabel = flowItem->labelRect();
    QVERIFY(!flowLabel.isNull());

    const EntityId below = controller.createVariable(ElementKind::Variable, QPointF(0.0, 500.0));
    const EntityId connector = controller.createConnector(below, flow);
    QVERIFY(connector != 0);
    auto *arrow = dynamic_cast<ArrowItem *>(scene.item(connector));
    QVERIFY(arrow);
    QVERIFY2(pathStaysOutOf(arrow->geometryPath(), flowLabel), "bezier arrow crosses flow label");

    Route straight;
    straight.mode = RouteMode::Straight;
    controller.setRoute(connector, straight);
    QVERIFY2(pathStaysOutOf(arrow->geometryPath(), flowLabel), "straight arrow crosses flow label");

    const EntityId cloudId = controller.createCloud(QPointF(400.0, 0.0));
    const EntityId stockC = controller.createVariable(ElementKind::Stock, QPointF(400.0, 300.0));
    const EntityId cloudFlow = controller.createFlow(stockC, cloudId);
    auto *cloudFlowItem = dynamic_cast<FlowItem *>(scene.item(cloudFlow));
    QVERIFY(cloudFlowItem);
    const QRectF cloudName(QPointF(400.0 - 60.0, 28.0), QSizeF(120.0, 24.0));
    QVERIFY2(pathStaysOutOf(cloudFlowItem->geometryPath(), cloudName), "straight flow crosses cloud name");

    Route bezier;
    bezier.mode = RouteMode::Bezier;
    controller.setRoute(cloudFlow, bezier);
    QVERIFY2(pathStaysOutOf(cloudFlowItem->geometryPath(), cloudName), "bezier flow crosses cloud name");
}

void TestEditor::variableRectangleAndFlowLabelHit()
{
    DocumentController controller;
    const EntityId variable = controller.createVariable(ElementKind::Variable, QPointF());
    controller.setEquation(variable, "2");
    QVERIFY(controller.setModelParameter(variable, true));
    const EntityId stock = controller.createVariable(ElementKind::Stock, QPointF(300.0, 0.0));
    const EntityId cloud = controller.createCloud(QPointF(600.0, 0.0));
    const EntityId flow = controller.createFlow(stock, cloud);
    DiagramScene scene(&controller);
    auto *variableItem = dynamic_cast<VariableItem *>(scene.item(variable));
    auto *flowItem = dynamic_cast<FlowItem *>(scene.item(flow));
    QVERIFY(variableItem && flowItem);
    const QFontMetricsF metrics(variableItem->labelFont());
    const double expectedHalfWidth = std::ceil(metrics.horizontalAdvance(QStringLiteral("Variable1"))) / 2.0 + 4.0;
    const double expectedHalfHeight = metrics.height() / 2.0 + 4.0;
    const double expectedHeight = expectedHalfHeight * 2.0 + metrics.height() + 2.0;
    QPainterPath rectangle;
    rectangle.addRect(QRectF(-expectedHalfWidth, -expectedHeight / 2.0, expectedHalfWidth * 2.0, expectedHeight));
    QVERIFY2(variableItem->shape().boundingRect() == rectangle.boundingRect(),
        qPrintable(QString::number(variableItem->shape().boundingRect().width())));
    QCOMPARE(metrics.elidedText(QStringLiteral("Variable1"), Qt::ElideRight, variableItem->labelRect().width()),
        QStringLiteral("Variable1"));
    QCOMPARE(variableItem->boundaryPointToward(QPointF(100.0, 0.0)), QPointF(expectedHalfWidth, 0.0));
    const QPointF labelCenter = flowItem->labelRect().center();
    QVERIFY(flowItem->shape().contains(labelCenter));
    controller.renameElement(variable, "A much longer variable name");
    QVERIFY(variableItem->shape().boundingRect().width() > 90.0);
    QCOMPARE(variableItem->boundaryPointToward(QPointF(100.0, 0.0)).x(),
        variableItem->shape().boundingRect().width() / 2.0);
    variableItem->setSelected(true);
    DiagramView view(&scene);
    view.resize(800, 600);
    view.show();
    QVERIFY(QTest::qWaitForWindowExposed(&view));
    view.centerOn(variableItem);
    const QRect border = view.mapFromScene(variableItem->shape().boundingRect()).boundingRect();
    QApplication::processEvents();
    const QImage selectedImage = viewportImage(view);
    int transitions = 0;
    for (int y = border.top() - 1; y <= border.top() + 1; ++y) {
        bool previous = false;
        for (int x = border.left(); x <= border.right(); ++x) {
            const bool selected = selectedImage.pixelColor(x, y) != diagram_palette::CanvasBackgroundColor;
            transitions += selected != previous ? 1 : 0;
            previous = selected;
        }
    }
    QVERIFY(transitions > 2);
    int maximumVerticalSelection = 0;
    for (int x = border.left(); x <= border.right(); ++x) {
        int run = 0;
        for (int y = border.top() - 2; y <= border.top() + 3; ++y) {
            if (selectedImage.pixelColor(x, y) == diagram_palette::SelectionColor) {
                ++run;
                maximumVerticalSelection = std::max(maximumVerticalSelection, run);
            } else {
                run = 0;
            }
        }
    }
    QVERIFY(maximumVerticalSelection >= 2);
    scene.clearSelection();
    QTest::mouseClick(view.viewport(), Qt::LeftButton, Qt::NoModifier, view.mapFromScene(labelCenter));
    QVERIFY(flowItem->isSelected());
}

void TestEditor::routeModesAndGeometry()
{
    DocumentController controller;
    DiagramScene scene(&controller);
    const EntityId stock = controller.createVariable(ElementKind::Stock, QPointF(0.0, 0.0));
    const EntityId auxiliary = controller.createVariable(ElementKind::Variable, QPointF(240.0, 0.0));
    const EntityId id = controller.createConnector(stock, auxiliary);
    const Route defaultRoute = defaultConnectorRoute();
    auto *item = dynamic_cast<ArrowItem *>(scene.item(id));
    QVERIFY(!item->geometryPath().isEmpty());
    item->setSelected(true);
    scene.setSelectedRouteMode(RouteMode::Bezier);
    QCOMPARE(controller.document().view(kDefaultViewId).route(id).controlPoints.size(), std::size_t(1));
    QVERIFY(!item->geometryPath().isEmpty());
    QVERIFY(!item->arrowHead().isEmpty());
    const auto controls = controller.document().view(kDefaultViewId).route(id).controlPoints;
    const QPointF handle = item->curveHandlePosition(controls.front());
    const QPointF expectedHandle = (scene.item(stock)->center() + 2.0 * item->scenePoint(controls.front())
        + scene.item(auxiliary)->center()) / 4.0;
    QVERIFY(QLineF(handle, expectedHandle).length() < 1e-9);
    controller.undoStack().undo();
    QCOMPARE(controller.document().view(kDefaultViewId).route(id).mode, RouteMode::Bezier);
    scene.setSelectedRouteMode(RouteMode::Straight);
    QVERIFY(controller.document().view(kDefaultViewId).route(id).controlPoints.empty());
    scene.resetSelectedRoute();
    QCOMPARE(controller.document().view(kDefaultViewId).route(id), defaultRoute);
    scene.toggleSelectedRouteLock();
    QVERIFY(controller.document().view(kDefaultViewId).route(id).locked);
    controller.undoStack().undo();
    QVERIFY(!controller.document().view(kDefaultViewId).route(id).locked);
}

void TestEditor::bezierControlGeometry()
{
    DocumentController controller;
    DiagramScene scene(&controller);
    const EntityId stock = controller.createVariable(ElementKind::Stock, QPointF());
    const EntityId auxiliary = controller.createVariable(ElementKind::Variable, QPointF(240.0, 0.0));
    const EntityId connector = controller.createConnector(stock, auxiliary);
    auto *arrow = dynamic_cast<ArrowItem *>(scene.item(connector));
    arrow->setSelected(true);

    Route route = defaultConnectorRoute();
    route.manual = true;
    controller.setRoute(connector, route);
    const QPointF source = scene.item(stock)->center();
    const QPointF target = scene.item(auxiliary)->center();
    const QPointF control = arrow->scenePoint(route.controlPoints.front());
    const QPointF handle = arrow->curveHandlePosition(route.controlPoints.front());
    const RoutePoint roundTrip = arrow->curveHandleToRoutePoint(handle);
    QVERIFY(std::abs(roundTrip.relative.x - route.controlPoints.front().relative.x) < 1e-9);
    QVERIFY(std::abs(roundTrip.relative.y - route.controlPoints.front().relative.y) < 1e-9);

    QPainterPath original;
    original.moveTo(source);
    original.quadTo(control, target);
    const QPolygonF originalPolygon = original.toSubpathPolygons().front();
    const QPolygonF visiblePolygon = arrow->geometryPath().toSubpathPolygons().front();
    QVERIFY(visiblePolygon.size() > 2);
    const auto nearestOnPolygon = [](const QPolygonF &polygon, const QPointF &point) {
        double nearest = std::numeric_limits<double>::max();
        for (int index = 1; index < polygon.size(); ++index) {
            const QPointF start = polygon[index - 1];
            const QPointF segment = polygon[index] - start;
            const double lengthSquared = QPointF::dotProduct(segment, segment);
            if (lengthSquared < 1e-12)
                continue;
            const double ratio = std::clamp(QPointF::dotProduct(point - start, segment) / lengthSquared, 0.0, 1.0);
            nearest = std::min(nearest, QLineF(point, start + ratio * segment).length());
        }
        return nearest;
    };
    for (const QPointF &point : visiblePolygon)
        QVERIFY2(nearestOnPolygon(originalPolygon, point) < 0.75,
            qPrintable(QStringLiteral("nearest=%1").arg(nearestOnPolygon(originalPolygon, point))));
    QVERIFY2(nearestOnPolygon(originalPolygon, handle) < 0.75, "handle is not on the curve");
    const auto distanceToOutline = [&nearestOnPolygon](const DiagramItem *item, const QPointF &scenePoint) {
        const QPointF point = item->mapFromScene(scenePoint);
        const QPolygonF polygon = item->shape().toSubpathPolygons().front();
        return nearestOnPolygon(polygon, point);
    };
    QVERIFY(distanceToOutline(scene.item(stock), visiblePolygon.first()) < 0.75);
    QVERIFY(distanceToOutline(scene.item(auxiliary), visiblePolygon.last()) < 0.75);
    QVERIFY(QLineF(visiblePolygon.first(), source).length() > 1.0);
    QVERIFY(QLineF(visiblePolygon.last(), target).length() > 1.0);

    Route twoPoints = route;
    twoPoints.controlPoints.push_back({0.75, -20.0});
    controller.setRoute(connector, twoPoints);
    QCOMPARE(controller.document().view(kDefaultViewId).route(connector).controlPoints.size(), std::size_t(1));
}

void TestEditor::flowRoutesAndValveGeometry()
{
    const auto checkValve = [](const QPointF &targetPosition, bool bezier) {
        DocumentController controller;
        DiagramScene scene(&controller);
        const EntityId stock = controller.createVariable(ElementKind::Stock, QPointF());
        const EntityId cloud = controller.createCloud(targetPosition);
        const EntityId id = controller.createFlow(stock, cloud);
        auto *flow = dynamic_cast<FlowItem *>(scene.item(id));
        const QVector<QPainterPath> pipelines = flow->linePaths();
        QCOMPARE(pipelines.size(), 2);
        const QPolygonF arrow = flow->arrowHead();
        QCOMPARE(flow->arrowSize(), 16.0);
        QVERIFY(QLineF(arrow[1], arrow[2]).length() > 12.0);
        const QPointF arrowBase = (arrow[1] + arrow[2]) / 2.0;
        for (const QPainterPath &pipeline : pipelines) {
            QVERIFY(QLineF(pipeline.pointAtPercent(1.0), arrow[0]).length()
                    >= QLineF(arrowBase, arrow[0]).length());
        }
        if (bezier) {
            flow->setSelected(true);
            scene.setSelectedRouteMode(RouteMode::Bezier);
        }
        const QVector<QPolygonF> polygons = flow->valvePolygons();
        QCOMPARE(polygons.size(), 2);
        const QPainterPath path = flow->geometryPath();
        const QPointF tangent = path.pointAtPercent(0.5001) - path.pointAtPercent(0.4999);
        const QPointF axis = polygons[0][0] - polygons[1][0];
        QVERIFY(std::abs(QPointF::dotProduct(tangent, axis)) < 1e-6);
        QCOMPARE(flow->route().mode, bezier ? RouteMode::Bezier : RouteMode::Straight);
    };
    checkValve(QPointF(300.0, 0.0), false);
    checkValve(QPointF(0.0, 300.0), false);
    checkValve(QPointF(240.0, 180.0), false);
    checkValve(QPointF(240.0, 180.0), true);

    DocumentController shortController;
    DiagramScene shortScene(&shortController);
    const EntityId shortStock = shortController.createVariable(ElementKind::Stock, QPointF());
    const EntityId shortCloud = shortController.createCloud(QPointF(70.0, 0.0));
    const EntityId shortFlow = shortController.createFlow(shortStock, shortCloud);
    QVERIFY(dynamic_cast<FlowItem *>(shortScene.item(shortFlow))->linePaths().isEmpty());

    DocumentController controller;
    DiagramScene scene(&controller);
    const EntityId detached = controller.createFlow(0, 0, QPointF(0.0, 0.0), QPointF(200.0, 0.0));
    QVERIFY(detached != 0);
    const auto *blankFlow = static_cast<const Flow *>(controller.document().find(detached));
    QCOMPARE(controller.document().find(blankFlow->endpoints().from)->kind(), ElementKind::Cloud);
    QCOMPARE(controller.document().find(blankFlow->endpoints().to)->kind(), ElementKind::Cloud);
    scene.item(detached)->setSelected(true);
    int visibleEndpointHandles = 0;
    for (QGraphicsItem *item : scene.items()) {
        const auto *handle = qgraphicsitem_cast<ControlPointHandle *>(item);
        if (handle && handle->isVisible() && handle->role() != ControlPointHandle::Role::ControlPoint)
            ++visibleEndpointHandles;
    }
    QCOMPARE(visibleEndpointHandles, 2);
    Route invalid;
    invalid.mode = RouteMode::Orthogonal;
    controller.setRoute(detached, invalid);
    QCOMPARE(controller.document().view(kDefaultViewId).route(detached).mode, RouteMode::Straight);
}

void TestEditor::bidirectionalFlowBoundaries()
{
    DocumentController controller;
    DiagramScene scene(&controller);
    const EntityId stock = controller.createVariable(ElementKind::Stock, QPointF());
    const EntityId cloud = controller.createCloud(QPointF(300.0, 0.0));
    const EntityId id = controller.createFlow(stock, cloud);
    auto *flow = dynamic_cast<FlowItem *>(scene.item(id));
    QVERIFY(flow);
    QVERIFY(!flow->bidirectional());
    QVERIFY(flow->sourceArrowPath().isEmpty());

    const auto setBoundary = [&controller, id](double minimum, bool enabled) {
        ElementSnapshot data = *controller.document().capture(id);
        data.boundaryCheck = BoundaryCheck {enabled, minimum, 100.0};
        QVERIFY(controller.applyDefinition(data));
    };
    setBoundary(-1.0, true);
    QVERIFY(flow->bidirectional());
    const QPainterPath source = flow->sourceArrowPath();
    QVERIFY(!flow->arrowHead().isEmpty());
    QCOMPARE(source.elementCount(), 3);
    QCOMPARE(source.elementAt(0).type, QPainterPath::MoveToElement);
    QCOMPARE(source.elementAt(1).type, QPainterPath::LineToElement);
    QCOMPARE(source.elementAt(2).type, QPainterPath::LineToElement);
    const QPointF tip = source.elementAt(1);
    QCOMPARE(tip, flow->geometryPath().elementAt(0));
    const QPointF base = (QPointF(source.elementAt(0)) + QPointF(source.elementAt(2))) / 2.0;
    QVERIFY(QLineF(tip, base).length() > 8.0);
    const QVector<QPainterPath> pipelines = flow->linePaths();
    QCOMPARE(pipelines.size(), 2);
    const auto distanceToSegment = [](const QPointF &point, const QLineF &segment) {
        const QPointF delta = segment.p2() - segment.p1();
        const qreal lengthSquared = QPointF::dotProduct(delta, delta);
        if (lengthSquared < 1e-12)
            return QLineF(point, segment.p1()).length();
        const qreal projection = qBound(0.0,
            QPointF::dotProduct(point - segment.p1(), delta) / lengthSquared, 1.0);
        return QLineF(point, segment.p1() + projection * delta).length();
    };
    for (int index = 0; index < pipelines.size(); ++index) {
        const QPointF armEnd = source.elementAt(index == 0 ? 0 : 2);
        const qreal distance = distanceToSegment(pipelines[index].pointAtPercent(0.0), QLineF(tip, armEnd));
        QVERIFY(distance >= 0.5);
        QVERIFY(distance <= 1.5);
    }

    const QRectF bounds = flow->boundingRect();
    constexpr qreal scale = 4.0;
    QImage image(qCeil(bounds.width() * scale), qCeil(bounds.height() * scale), QImage::Format_ARGB32);
    image.fill(Qt::white);
    QPainter painter(&image);
    painter.scale(scale, scale);
    painter.translate(-bounds.topLeft());
    QStyleOptionGraphicsItem option;
    flow->paint(&painter, &option, nullptr);
    painter.end();
    const auto pixelAt = [&image, bounds, scale](const QPointF &point) {
        const QPointF scaled = (point - bounds.topLeft()) * scale;
        return image.pixelColor(qRound(scaled.x()), qRound(scaled.y()));
    };
    const QPointF sourceInterior = (QPointF(source.elementAt(0)) + tip + QPointF(source.elementAt(2))) / 3.0;
    QCOMPARE(pixelAt(sourceInterior), QColor(Qt::white));
    const QPointF sourceStroke = (QPointF(source.elementAt(0)) + tip) / 2.0;
    QCOMPARE(pixelAt(sourceStroke), QColor(diagram_palette::EntityOutlineColor));
    const QPolygonF target = flow->arrowHead();
    const QPointF targetInterior = (target[0] + target[1] + target[2]) / 3.0;
    QCOMPARE(pixelAt(targetInterior), QColor(diagram_palette::EntityOutlineColor));

    QCOMPARE(flow->from(), scene.item(stock));
    QCOMPARE(flow->to(), scene.item(cloud));
    flow->setSimulationValue(10.0, true);
    QCOMPARE(flow->sourceArrowPath(), source);
    flow->setSimulationValue(-10.0, true);
    QCOMPARE(flow->sourceArrowPath(), source);
    flow->setSimulationValue({}, false);

    setBoundary(-1.0, false);
    QVERIFY(flow->bidirectional());
    setBoundary(-std::numeric_limits<double>::infinity(), false);
    QVERIFY(flow->bidirectional());
    setBoundary(0.0, false);
    QVERIFY(!flow->bidirectional());
    QVERIFY(flow->sourceArrowPath().isEmpty());
    controller.undoStack().undo();
    QVERIFY(flow->bidirectional());
    controller.undoStack().redo();
    QVERIFY(!flow->bidirectional());

    setBoundary(-10.0, false);
    const QByteArray xml = qds::io::DocumentFile::toXml(controller.document(), {});
    QVERIFY(!xml.isEmpty());
    Document loaded;
    qds::io::Workspace workspace;
    QString error;
    QVERIFY2(qds::io::DocumentFile::fromXml(xml, loaded, workspace, &error), qPrintable(error));
    DocumentController restored;
    DiagramScene restoredScene(&restored);
    restored.replaceDocument(std::move(loaded));
    auto *restoredFlow = dynamic_cast<FlowItem *>(restoredScene.item(id));
    QVERIFY(restoredFlow && restoredFlow->bidirectional());
    QVERIFY(!restoredFlow->sourceArrowPath().isEmpty());

    DocumentController shortController;
    DiagramScene shortScene(&shortController);
    const EntityId shortStock = shortController.createVariable(ElementKind::Stock, QPointF());
    const EntityId shortCloud = shortController.createCloud(QPointF(70.0, 0.0));
    const EntityId shortFlow = shortController.createFlow(shortStock, shortCloud);
    ElementSnapshot shortData = *shortController.document().capture(shortFlow);
    shortData.boundaryCheck->minimum = -1.0;
    QVERIFY(shortController.applyDefinition(shortData));
    auto *shortItem = dynamic_cast<FlowItem *>(shortScene.item(shortFlow));
    QVERIFY(shortItem->bidirectional());
    QVERIFY(shortItem->linePaths().isEmpty());
}

void TestEditor::flowLabelRepaint()
{
    DocumentController controller;
    DiagramScene scene(&controller);
    scene.setGridVisible(false);
    const EntityId stock = controller.createVariable(ElementKind::Stock, QPointF(0.0, 0.0));
    const EntityId cloud = controller.createCloud(QPointF(400.0, 0.0));
    const EntityId flow = controller.createFlow(stock, cloud);
    controller.renameElement(flow, QStringLiteral("Flow label repaint"));
    auto *item = dynamic_cast<FlowItem *>(scene.item(flow));
    QVERIFY(item->boundingRect().contains(item->labelRect()));

    DiagramView view(&scene);
    view.resize(640, 480);
    view.centerOn(200.0, 0.0);
    view.show();
    QVERIFY(QTest::qWaitForWindowExposed(&view));
    QTest::qWait(20);
    const QImage before = view.grab().toImage();
    const QRect oldLabel = view.mapFromScene(item->labelRect()).boundingRect().adjusted(-2, -2, 2, 2);
    const QColor background(250, 250, 250);
    int paintedBefore = 0;
    for (int y = oldLabel.top(); y <= oldLabel.bottom(); ++y) {
        for (int x = oldLabel.left(); x <= oldLabel.right(); ++x) {
            if (before.pixelColor(x, y) != background)
                ++paintedBefore;
        }
    }
    QVERIFY(paintedBefore > 0);

    controller.moveElements({{stock, QPointF(160.0, 100.0)}});
    QTest::qWait(20);
    const QImage after = view.grab().toImage();
    int remaining = 0;
    for (int y = oldLabel.top(); y <= oldLabel.bottom(); ++y) {
        for (int x = oldLabel.left(); x <= oldLabel.right(); ++x) {
            if (after.pixelColor(x, y) != background)
                ++remaining;
        }
    }
    QCOMPARE(remaining, 0);
}

void TestEditor::flowDefaultAndSelectionColors()
{
    DocumentController controller;
    DiagramScene scene(&controller);
    scene.setGridVisible(false);
    const EntityId stock = controller.createVariable(ElementKind::Stock, QPointF(0.0, 0.0));
    const EntityId cloud = controller.createCloud(QPointF(400.0, 0.0));
    const EntityId flow = controller.createFlow(stock, cloud);
    auto *item = dynamic_cast<FlowItem *>(scene.item(flow));
    QVERIFY(item);

    DiagramView view(&scene);
    view.resize(640, 480);
    view.centerOn(200.0, 0.0);
    view.show();
    QVERIFY(QTest::qWaitForWindowExposed(&view));
    QTest::qWait(20);
    const QImage normal = view.grab().toImage();
    QVERIFY(itemColorCount(normal, view, item, diagram_palette::EntityOutlineColor) > 0);
    QCOMPARE(itemColorCount(normal, view, item, diagram_palette::SelectionColor), 0);

    item->setSelected(true);
    QTest::qWait(20);
    const QImage selected = view.grab().toImage();
    QVERIFY(itemColorCount(selected, view, item, diagram_palette::SelectionColor) > 0);

    item->setSelected(false);
    QTest::qWait(20);
    const QImage restored = view.grab().toImage();
    QVERIFY(itemColorCount(restored, view, item, diagram_palette::EntityOutlineColor) > 0);
    QCOMPARE(itemColorCount(restored, view, item, diagram_palette::SelectionColor), 0);
}

void TestEditor::bezierControlGuideRendering()
{
    DocumentController controller;
    DiagramScene scene(&controller);
    scene.setGridVisible(false);
    const EntityId stock = controller.createVariable(ElementKind::Stock, QPointF(0.0, 0.0));
    const EntityId auxiliary = controller.createVariable(ElementKind::Variable, QPointF(300.0, 0.0));
    const EntityId id = controller.createConnector(stock, auxiliary);
    auto *item = dynamic_cast<ArrowItem *>(scene.item(id));
    item->setSelected(true);
    QVERIFY(item->zValue() > scene.item(stock)->zValue());
    Route route;
    route.mode = RouteMode::Bezier;
    route.manual = true;
    route.controlPoints = {{0.5, -100.0}};
    controller.setRoute(id, route);
    const QPointF handlePosition = item->curveHandlePosition(item->route().controlPoints.front());
    QVERIFY(item->boundingRect().contains(handlePosition));

    DiagramView view(&scene);
    view.resize(640, 480);
    view.centerOn(150.0, 0.0);
    view.show();
    QVERIFY(QTest::qWaitForWindowExposed(&view));
    QTest::qWait(20);
    const QImage before = view.grab().toImage();
    QVector<QPoint> samples;
    const QPoint handlePixel = view.mapFromScene(handlePosition);
    for (int dx = -2; dx <= 2; ++dx)
        for (int dy = -2; dy <= 2; ++dy)
            samples.append(handlePixel + QPoint(dx, dy));

    route.controlPoints = {{0.5, 100.0}};
    controller.setRoute(id, route);
    QTest::qWait(20);
    const QImage after = view.grab().toImage();
    int clearedPixels = 0;
    const QColor background(250, 250, 250);
    for (const QPoint &sample : samples) {
        if (before.pixelColor(sample) != background && after.pixelColor(sample) == background)
            ++clearedPixels;
    }
    QVERIFY(clearedPixels > 0);

    item->setSelected(false);
    QTest::qWait(20);
    const QImage deselected = view.grab().toImage();
    view.viewport()->repaint();
    const QImage deselectedRepaint = view.grab().toImage();
    QCOMPARE(deselected, deselectedRepaint);
    int exteriorSamples = 0;
    const QRectF stockBounds = scene.item(stock)->sceneBoundingRect().adjusted(-2.0, -2.0, 2.0, 2.0);
    const QRectF auxBounds = scene.item(auxiliary)->sceneBoundingRect().adjusted(-2.0, -2.0, 2.0, 2.0);
    for (const QPoint &sample : samples) {
        const QPointF scenePoint = view.mapToScene(sample);
        if (stockBounds.contains(scenePoint) || auxBounds.contains(scenePoint))
            continue;
        QCOMPARE(deselected.pixelColor(sample), background);
        ++exteriorSamples;
    }
    QVERIFY(exteriorSamples > 0);

    auto visibleHandleCount = [&scene]() {
        int count = 0;
        for (QGraphicsItem *sceneItem : scene.items()) {
            if (qgraphicsitem_cast<ControlPointHandle *>(sceneItem) && sceneItem->isVisible())
                ++count;
        }
        return count;
    };
    item->setSelected(true);
    QCOMPARE(visibleHandleCount(), 3);
    scene.item(stock)->setSelected(true);
    QCOMPARE(visibleHandleCount(), 0);
    scene.item(stock)->setSelected(false);
    QCOMPARE(visibleHandleCount(), 3);

    QGraphicsSceneMouseEvent press(QEvent::GraphicsSceneMousePress);
    press.setButton(Qt::LeftButton);
    press.setButtons(Qt::LeftButton);
    press.setModifiers(Qt::ControlModifier);
    press.setScenePos(QPointF(500.0, 500.0));
    QApplication::sendEvent(&scene, &press);
    QCOMPARE(visibleHandleCount(), 0);
    QGraphicsSceneMouseEvent release(QEvent::GraphicsSceneMouseRelease);
    release.setButton(Qt::LeftButton);
    release.setModifiers(Qt::ControlModifier);
    release.setScenePos(QPointF(550.0, 550.0));
    QApplication::sendEvent(&scene, &release);
    QCOMPARE(visibleHandleCount(), 3);
}

void TestEditor::controlPointMouseRepaint()
{
    DocumentController controller;
    DiagramScene scene(&controller);
    scene.setGridVisible(false);
    const EntityId susceptible = controller.createVariable(ElementKind::Stock, QPointF(-60.0, 160.0));
    const EntityId infectious = controller.createVariable(ElementKind::Stock, QPointF(240.0, 180.0));
    const EntityId flow = controller.createFlow(susceptible, infectious);
    const EntityId connector = controller.createConnector(infectious, flow);
    Route route = controller.document().view(kDefaultViewId).route(connector);
    route.manual = true;
    route.controlPoints = {{0.44, 95.7873751542345}};
    controller.setRoute(connector, route);
    auto *arrow = dynamic_cast<ArrowItem *>(scene.item(connector));
    arrow->setSelected(true);

    ControlPointHandle *handle = nullptr;
    for (QGraphicsItem *item : scene.items()) {
        auto *candidate = qgraphicsitem_cast<ControlPointHandle *>(item);
        if (candidate && candidate->routeId() == connector && candidate->index() == 0)
            handle = candidate;
    }
    QVERIFY(handle);

    DiagramView view(&scene);
    view.resize(640, 480);
    view.centerOn(120.0, 80.0);
    view.show();
    QVERIFY(QTest::qWaitForWindowExposed(&view));
    QTest::qWait(20);
    QVector<QPoint> samples;
    const QPoint handlePixel = view.mapFromScene(handle->pos());
    for (int dx = -2; dx <= 2; ++dx)
        for (int dy = -2; dy <= 2; ++dy)
            samples.append(handlePixel + QPoint(dx, dy));
    const QImage before = view.grab().toImage();
    const QColor background(250, 250, 250);
    int painted = 0;
    for (const QPoint &sample : samples)
        painted += before.pixelColor(sample) != background ? 1 : 0;
    QVERIFY(painted > 0);

    const QPoint start = view.mapFromScene(handle->pos());
    const QPoint end = view.mapFromScene(handle->pos() + QPointF(-100.0, -150.0));
    QCOMPARE(view.itemAt(start), handle);
    QMouseEvent press(QEvent::MouseButtonPress, start, view.viewport()->mapToGlobal(start), Qt::LeftButton, Qt::LeftButton, Qt::NoModifier);
    QApplication::sendEvent(view.viewport(), &press);
    QCOMPARE(scene.mouseGrabberItem(), handle);
    QMouseEvent move(QEvent::MouseMove, end, view.viewport()->mapToGlobal(end), Qt::NoButton, Qt::LeftButton, Qt::NoModifier);
    QApplication::sendEvent(view.viewport(), &move);
    const QImage dragged = view.grab().toImage();
    view.viewport()->repaint();
    const QImage cleanlyRepainted = view.grab().toImage();
    QCOMPARE(dragged, cleanlyRepainted);

    QMouseEvent release(QEvent::MouseButtonRelease, end, view.viewport()->mapToGlobal(end), Qt::LeftButton, Qt::NoButton, Qt::NoModifier);
    QApplication::sendEvent(view.viewport(), &release);
    QTest::qWait(20);
    const QImage after = view.grab().toImage();
    view.viewport()->repaint();
    const QImage afterRepaint = view.grab().toImage();
    QCOMPARE(after, afterRepaint);
}

void TestEditor::automaticControlPointMouseEdit()
{
    DocumentController controller;
    DiagramScene scene(&controller);
    const EntityId stock = controller.createVariable(ElementKind::Stock, QPointF(0.0, 0.0));
    const EntityId auxiliary = controller.createVariable(ElementKind::Variable, QPointF(300.0, 0.0));
    const EntityId connector = controller.createConnector(stock, auxiliary);
    auto *arrow = dynamic_cast<ArrowItem *>(scene.item(connector));
    const Route route = defaultConnectorRoute();
    controller.setRoute(connector, route);
    arrow->setSelected(true);

    DiagramView view(&scene);
    view.resize(640, 480);
    view.centerOn(150.0, 0.0);
    view.show();
    QVERIFY(QTest::qWaitForWindowExposed(&view));
    QTest::qWait(20);
    const QPointF handlePosition = arrow->curveHandlePosition(route.controlPoints.front());
    const QPoint start = view.mapFromScene(handlePosition);
    auto *topHandle = qgraphicsitem_cast<ControlPointHandle *>(view.itemAt(start));
    QVERIFY(topHandle && topHandle->role() == ControlPointHandle::Role::ControlPoint);

    const QPoint end = view.mapFromScene(handlePosition + QPointF(80.0, 80.0));
    QMouseEvent press(QEvent::MouseButtonPress, start, view.viewport()->mapToGlobal(start), Qt::LeftButton, Qt::LeftButton, Qt::NoModifier);
    QApplication::sendEvent(view.viewport(), &press);
    QCOMPARE(scene.mouseGrabberItem(), topHandle);
    QMouseEvent move(QEvent::MouseMove, end, view.viewport()->mapToGlobal(end), Qt::NoButton, Qt::LeftButton, Qt::NoModifier);
    QApplication::sendEvent(view.viewport(), &move);
    const QPainterPath previewPath = arrow->geometryPath();
    for (QGraphicsItem *sceneItem : scene.items()) {
        auto *handle = qgraphicsitem_cast<ControlPointHandle *>(sceneItem);
        if (!handle || !handle->isVisible() || handle->routeId() != connector)
            continue;
        if (handle->role() == ControlPointHandle::Role::Source)
            QCOMPARE(handle->pos(), previewPath.pointAtPercent(0.0));
        else if (handle->role() == ControlPointHandle::Role::Target)
            QCOMPARE(handle->pos(), previewPath.pointAtPercent(1.0));
    }
    QMouseEvent release(QEvent::MouseButtonRelease, end, view.viewport()->mapToGlobal(end), Qt::LeftButton, Qt::NoButton, Qt::NoModifier);
    QApplication::sendEvent(view.viewport(), &release);

    const Route edited = controller.document().view(kDefaultViewId).route(connector);
    QVERIFY(edited.manual);
    QCOMPARE(edited.controlPoints.size(), std::size_t(1));
    QVERIFY(!edited.controlPoints.front().automatic);
    const QPointF expectedHandle = scene.snapPoint(handlePosition + QPointF(80.0, 80.0));
    QVERIFY(QLineF(arrow->curveHandlePosition(edited.controlPoints.front()), expectedHandle).length() < 1e-6);
    QCOMPARE(view.itemAt(view.mapFromScene(topHandle->pos())), topHandle);
}

void TestEditor::controlPointDoubleClick()
{
    DocumentController controller;
    DiagramScene scene(&controller);
    const EntityId stock = controller.createVariable(ElementKind::Stock, QPointF(0.0, 0.0));
    const EntityId auxiliary = controller.createVariable(ElementKind::Variable, QPointF(240.0, 0.0));
    const EntityId id = controller.createConnector(stock, auxiliary);
    controller.setRoute(id, Route());
    QGraphicsSceneMouseEvent event(QEvent::GraphicsSceneMouseDoubleClick);
    event.setButton(Qt::LeftButton);
    event.setButtons(Qt::LeftButton);
    event.setScenePos(QPointF(120.0, 0.0));
    QApplication::sendEvent(&scene, &event);
    QCOMPARE(controller.document().view(kDefaultViewId).route(id).controlPoints.size(), std::size_t(1));
    controller.undoStack().undo();
    QVERIFY(controller.document().view(kDefaultViewId).route(id).controlPoints.empty());

    QGraphicsScene handleScene;
    auto *handle = new ControlPointHandle(id, 0, ControlPointHandle::Role::ControlPoint, QPointF());
    handleScene.addItem(handle);
    qRegisterMetaType<EntityId>("qds::core::EntityId");
    QSignalSpy removeSpy(handle, &ControlPointHandle::removeRequested);
    QGraphicsSceneMouseEvent removeEvent(QEvent::GraphicsSceneMouseDoubleClick);
    removeEvent.setScenePos(QPointF());
    removeEvent.setButton(Qt::LeftButton);
    removeEvent.setButtons(Qt::LeftButton);
    QApplication::sendEvent(&handleScene, &removeEvent);
    QCOMPARE(removeSpy.count(), 1);
}

void TestEditor::reconnectUndo()
{
    DocumentController controller;
    DiagramScene scene(&controller);
    const EntityId first = controller.createVariable(ElementKind::Stock, QPointF(0.0, 0.0));
    const EntityId second = controller.createVariable(ElementKind::Stock, QPointF(100.0, 0.0));
    const EntityId auxiliary = controller.createVariable(ElementKind::Variable, QPointF(200.0, 0.0));
    const EntityId id = controller.createConnector(first, auxiliary);
    QVERIFY(controller.reconnectConnector(id, second, auxiliary));
    QCOMPARE(dynamic_cast<ArrowItem *>(scene.item(id))->from(), scene.item(second));
    controller.undoStack().undo();
    QCOMPARE(dynamic_cast<ArrowItem *>(scene.item(id))->from(), scene.item(first));
    QVERIFY(!controller.reconnectConnector(id, 9999, auxiliary));

    const EntityId cloud = controller.createCloud(QPointF(400.0, 0.0));
    const EntityId flow = controller.createFlow(first, cloud);
    QVERIFY(controller.reconnectFlow(flow, second, cloud));
    QCOMPARE(static_cast<const Flow *>(controller.document().find(flow))->endpoints().from, second);
    controller.undoStack().undo();
    QCOMPARE(static_cast<const Flow *>(controller.document().find(flow))->endpoints().from, first);
}

void TestEditor::boundaryEndpoints()
{
    DocumentController controller;
    DiagramScene scene(&controller);
    const EntityId stock = controller.createVariable(ElementKind::Stock, QPointF(0.0, 0.0));
    DiagramItem *item = scene.item(stock);
    QCOMPARE(item->boundaryPointToward(QPointF(100.0, 0.0)), QPointF(60.0, 0.0));
    QCOMPARE(item->boundaryPointToward(QPointF(0.0, 100.0)), QPointF(0.0, 25.0));
    QCOMPARE(item->boundaryPointToward(QPointF(0.0, 0.0)), QPointF(0.0, 0.0));
}

void TestEditor::sirCanvasConnections()
{
    Document imported;
    QString error;
    QVERIFY2(qds::io::XmileFile::importFile(QStringLiteral(QDS_SIR_XMILE_PATH), imported, &error), qPrintable(error));
    DocumentController controller;
    DiagramScene scene(&controller);
    controller.replaceDocument(std::move(imported));
    const auto onFlowClipBoundary = [](const QPointF &localEndpoint) {
        if (std::abs(localEndpoint.x()) > 60.1 || localEndpoint.y() < -25.1 || localEndpoint.y() > 40.1)
            return false;
        return std::abs(std::abs(localEndpoint.x()) - 60.0) < 0.75
            || std::abs(localEndpoint.y() + 25.0) < 0.75
            || std::abs(localEndpoint.y() - 40.0) < 0.75;
    };
    int connectorCount = 0;
    for (const ViewElement *element : controller.document().view(kDefaultViewId).elements()) {
        if (element->kind() != ElementKind::Connector)
            continue;
        ++connectorCount;
        const auto &connector = static_cast<const Connector &>(*element);
        auto *arrow = dynamic_cast<ArrowItem *>(scene.item(connector.id()));
        QVERIFY(arrow && arrow->from() && arrow->to());
        for (DiagramItem *endpoint : {arrow->from(), arrow->to()}) {
            if (auto *flow = dynamic_cast<FlowItem *>(endpoint)) {
                QCOMPARE(flow->pos(), QPointF());
                QCOMPARE(flow->center(), flow->geometryPath().pointAtPercent(0.5));
                const DiagramItem *other = endpoint == arrow->from() ? arrow->to() : arrow->from();
                const QPointF boundary = flow->boundaryPointToward(other->center());
                const QPointF localBoundary = boundary - flow->center();
                QVERIFY2(onFlowClipBoundary(localBoundary),
                         qPrintable(QString("center=%1,%2 boundary=%3,%4")
                             .arg(flow->center().x()).arg(flow->center().y())
                             .arg(boundary.x()).arg(boundary.y())));
            }
        }
    }
    QCOMPARE(connectorCount, 6);

    const ModelElement *infectious = controller.document().findByName("infectious");
    QVERIFY(infectious);
    struct DependentPath {
        ArrowItem *arrow;
        FlowItem *flow;
        QPainterPath oldPath;
        QPointF oldCenter;
    };
    QVector<DependentPath> dependentPaths;
    for (const ViewElement *element : controller.document().view(kDefaultViewId).elements()) {
        if (element->kind() != ElementKind::Connector)
            continue;
        auto *arrow = dynamic_cast<ArrowItem *>(scene.item(element->id()));
        auto *flow = dynamic_cast<FlowItem *>(arrow->from());
        if (!flow)
            flow = dynamic_cast<FlowItem *>(arrow->to());
        if (flow && flow->connects(infectious->id()))
            dependentPaths.push_back({arrow, flow, arrow->geometryPath(), flow->center()});
    }
    QVERIFY(!dependentPaths.empty());

    DiagramView view(&scene);
    view.resize(900, 700);
    view.show();
    QVERIFY(QTest::qWaitForWindowExposed(&view));
    view.fitInView(scene.itemsBoundingRect().adjusted(-40.0, -40.0, 40.0, 40.0), Qt::KeepAspectRatio);
    QTest::qWait(20);
    const Vec2 infectiousPosition = controller.document().view(kDefaultViewId).position(infectious->id());
    controller.moveElements({{infectious->id(), QPointF(infectiousPosition.x + 80.0, infectiousPosition.y + 60.0)}});
    QTest::qWait(20);

    for (const DependentPath &dependent : dependentPaths) {
        QVERIFY(QLineF(dependent.flow->center(), dependent.oldCenter).length() > 1.0);
        const QPainterPath path = dependent.arrow->geometryPath();
        QVERIFY(path.elementCount() != dependent.oldPath.elementCount()
            || path.pointAtPercent(0.5) != dependent.oldPath.pointAtPercent(0.5));
        const bool flowIsSource = dependent.arrow->from() == dependent.flow;
        const int endpointIndex = flowIsSource ? 0 : path.elementCount() - 1;
        const int neighborIndex = flowIsSource ? 1 : path.elementCount() - 2;
        QVERIFY(endpointIndex >= 0 && neighborIndex >= 0);
        const QPointF endpoint(path.elementAt(endpointIndex));
        const QPointF localEndpoint = endpoint - dependent.flow->center();
        QVERIFY(onFlowClipBoundary(localEndpoint) || QLineF(endpoint, dependent.flow->center()).length() < 0.75);
        QVERIFY(QLineF(endpoint, dependent.flow->center()).length() <= 72.2);
    }

    controller.undoStack().undo();
    for (const DependentPath &dependent : dependentPaths) {
        QCOMPARE(dependent.flow->center(), dependent.oldCenter);
        QCOMPARE(dependent.arrow->geometryPath().pointAtPercent(0.5), dependent.oldPath.pointAtPercent(0.5));
    }
    controller.undoStack().redo();
    for (const DependentPath &dependent : dependentPaths) {
        QVERIFY(dependent.flow->center() != dependent.oldCenter);
        QVERIFY(dependent.arrow->geometryPath().pointAtPercent(0.5) != dependent.oldPath.pointAtPercent(0.5));
    }
}

void TestEditor::endpointHandleReconnect()
{
    DocumentController controller;
    DiagramScene scene(&controller);
    const EntityId source = controller.createVariable(ElementKind::Variable, QPointF(0.0, 0.0));
    const EntityId stock = controller.createVariable(ElementKind::Stock, QPointF(0.0, 200.0));
    const EntityId targetStock = controller.createVariable(ElementKind::Stock, QPointF(0.0, -200.0));
    const EntityId cloud = controller.createCloud(QPointF(400.0, 0.0));
    const EntityId flow = controller.createFlow(stock, cloud);
    const EntityId connector = controller.createConnector(source, flow);
    auto *arrow = dynamic_cast<ArrowItem *>(scene.item(connector));
    arrow->setSelected(true);

    ControlPointHandle *targetHandle = nullptr;
    for (QGraphicsItem *item : scene.items()) {
        auto *handle = qgraphicsitem_cast<ControlPointHandle *>(item);
        if (handle && handle->routeId() == connector && handle->index() == -2)
            targetHandle = handle;
    }
    QVERIFY(targetHandle);
    QCOMPARE(targetHandle->pos(), arrow->geometryPath().pointAtPercent(1.0));

    DiagramView view(&scene);
    view.resize(640, 480);
    view.show();
    QVERIFY(QTest::qWaitForWindowExposed(&view));
    const QPointF destination = scene.item(targetStock)->pos();
    view.centerOn(targetHandle);
    const QPoint start = view.mapFromScene(targetHandle->pos());
    const QPoint end = view.mapFromScene(destination);
    QCOMPARE(view.itemAt(start), targetHandle);
    QMouseEvent press(QEvent::MouseButtonPress, start, view.viewport()->mapToGlobal(start), Qt::LeftButton, Qt::LeftButton, Qt::NoModifier);
    QApplication::sendEvent(view.viewport(), &press);
    QCOMPARE(scene.mouseGrabberItem(), targetHandle);
    QMouseEvent move(QEvent::MouseMove, end, view.viewport()->mapToGlobal(end), Qt::NoButton, Qt::LeftButton, Qt::NoModifier);
    QApplication::sendEvent(view.viewport(), &move);
    QVERIFY2(QLineF(targetHandle->pos(), destination).length() < 0.75,
        qPrintable(QStringLiteral("handle=%1,%2 destination=%3,%4")
            .arg(targetHandle->pos().x()).arg(targetHandle->pos().y())
            .arg(destination.x()).arg(destination.y())));
    QVERIFY(arrow->previewing());
    QVERIFY(scene.item(targetStock)->isEndpointTargetHighlighted());
    QVERIFY(!scene.item(targetStock)->isSelected());
    QVERIFY(!scene.item(flow)->isEndpointTargetHighlighted());
    for (QGraphicsItem *item : scene.items()) {
        const auto *handle = qgraphicsitem_cast<ControlPointHandle *>(item);
        if (handle && handle->routeId() == connector && handle->role() == ControlPointHandle::Role::ControlPoint)
            QVERIFY(!handle->isVisible());
    }
    const QImage endpointDragged = view.grab().toImage();
    view.viewport()->repaint();
    const QImage cleanlyRepainted = view.grab().toImage();
    QCOMPARE(endpointDragged, cleanlyRepainted);
    QMouseEvent release(QEvent::MouseButtonRelease, end, view.viewport()->mapToGlobal(end), Qt::LeftButton, Qt::NoButton, Qt::NoModifier);
    QApplication::sendEvent(view.viewport(), &release);
    QVERIFY(!arrow->previewing());
    QVERIFY(!scene.item(targetStock)->isEndpointTargetHighlighted());
    QTest::qWait(20);
    const QImage reconnected = view.grab().toImage();
    view.viewport()->repaint();
    const QImage reconnectedRepaint = view.grab().toImage();
    QCOMPARE(reconnected, reconnectedRepaint);

    QCOMPARE(static_cast<const Connector *>(controller.document().find(connector))->to(), targetStock);
    controller.undoStack().undo();
    QCOMPARE(static_cast<const Connector *>(controller.document().find(connector))->to(), flow);

    view.centerOn(targetHandle);
    const QPoint invalidStart = view.mapFromScene(targetHandle->pos());
    const QPoint invalidEnd = view.mapFromScene(QPointF(-250.0, -250.0));
    QCOMPARE(view.itemAt(invalidStart), targetHandle);
    QMouseEvent invalidPress(QEvent::MouseButtonPress, invalidStart, view.viewport()->mapToGlobal(invalidStart), Qt::LeftButton, Qt::LeftButton, Qt::NoModifier);
    QApplication::sendEvent(view.viewport(), &invalidPress);
    QMouseEvent invalidMove(QEvent::MouseMove, invalidEnd, view.viewport()->mapToGlobal(invalidEnd), Qt::NoButton, Qt::LeftButton, Qt::NoModifier);
    QApplication::sendEvent(view.viewport(), &invalidMove);
    QVERIFY(!scene.item(targetStock)->isEndpointTargetHighlighted());
    QVERIFY(!scene.item(flow)->isEndpointTargetHighlighted());
    QMouseEvent invalidRelease(QEvent::MouseButtonRelease, invalidEnd, view.viewport()->mapToGlobal(invalidEnd), Qt::LeftButton, Qt::NoButton, Qt::NoModifier);
    QApplication::sendEvent(view.viewport(), &invalidRelease);
    QVERIFY(!arrow->previewing());
    QVERIFY(!scene.item(targetStock)->isEndpointTargetHighlighted());
    QVERIFY(!scene.item(flow)->isEndpointTargetHighlighted());
    QCOMPARE(static_cast<const Connector *>(controller.document().find(connector))->to(), flow);
    int restoredControlHandles = 0;
    for (QGraphicsItem *item : scene.items()) {
        const auto *handle = qgraphicsitem_cast<ControlPointHandle *>(item);
        if (handle && handle->isVisible() && handle->routeId() == connector
            && handle->role() == ControlPointHandle::Role::ControlPoint)
            ++restoredControlHandles;
    }
    QCOMPARE(restoredControlHandles, 1);
    QTest::qWait(20);
    const QImage cancelled = view.grab().toImage();
    view.viewport()->repaint();
    const QImage cancelledRepaint = view.grab().toImage();
    QCOMPARE(cancelled, cancelledRepaint);

    controller.undoStack().redo();
    QCOMPARE(static_cast<const Connector *>(controller.document().find(connector))->to(), targetStock);
    view.centerOn(targetHandle);
    const QPoint flowStart = view.mapFromScene(targetHandle->pos());
    const QPoint flowEnd = view.mapFromScene(scene.item(flow)->center());
    QCOMPARE(view.itemAt(flowStart), targetHandle);
    QMouseEvent flowPress(QEvent::MouseButtonPress, flowStart, view.viewport()->mapToGlobal(flowStart), Qt::LeftButton, Qt::LeftButton, Qt::NoModifier);
    QApplication::sendEvent(view.viewport(), &flowPress);
    QMouseEvent flowMove(QEvent::MouseMove, flowEnd, view.viewport()->mapToGlobal(flowEnd), Qt::NoButton, Qt::LeftButton, Qt::NoModifier);
    QApplication::sendEvent(view.viewport(), &flowMove);
    QVERIFY(scene.item(flow)->isEndpointTargetHighlighted());
    QVERIFY(!scene.item(flow)->isSelected());
    QVERIFY(!scene.item(targetStock)->isEndpointTargetHighlighted());
    QMouseEvent flowRelease(QEvent::MouseButtonRelease, flowEnd, view.viewport()->mapToGlobal(flowEnd), Qt::LeftButton, Qt::NoButton, Qt::NoModifier);
    QApplication::sendEvent(view.viewport(), &flowRelease);
    QVERIFY(!scene.item(flow)->isEndpointTargetHighlighted());
    QCOMPARE(static_cast<const Connector *>(controller.document().find(connector))->to(), flow);
    controller.undoStack().undo();
    QCOMPARE(static_cast<const Connector *>(controller.document().find(connector))->to(), targetStock);
    controller.undoStack().redo();
    QCOMPARE(static_cast<const Connector *>(controller.document().find(connector))->to(), flow);
}

void TestEditor::flowEndpointPreviewDependentsRepaint()
{
    DocumentController controller;
    DiagramScene scene(&controller);
    scene.setGridVisible(false);
    const EntityId sourceStock = controller.createVariable(ElementKind::Stock, QPointF());
    const EntityId oldTarget = controller.createVariable(ElementKind::Stock, QPointF(400.0, 0.0));
    const EntityId newTarget = controller.createVariable(ElementKind::Stock, QPointF(400.0, 400.0));
    const EntityId flow = controller.createFlow(sourceStock, oldTarget);
    const EntityId auxiliary = controller.createVariable(ElementKind::Variable, QPointF(-400.0, 400.0));
    const EntityId connector = controller.createConnector(auxiliary, flow);
    auto *flowItem = dynamic_cast<FlowItem *>(scene.item(flow));
    auto *arrow = dynamic_cast<ArrowItem *>(scene.item(connector));
    flowItem->setSelected(true);

    ControlPointHandle *targetHandle = nullptr;
    for (QGraphicsItem *item : scene.items()) {
        auto *handle = qgraphicsitem_cast<ControlPointHandle *>(item);
        if (handle && handle->routeId() == flow && handle->index() == -2)
            targetHandle = handle;
    }
    QVERIFY(targetHandle);
    DiagramView view(&scene);
    view.resize(900, 800);
    view.centerOn(QPointF(0.0, 200.0));
    view.show();
    QVERIFY(QTest::qWaitForWindowExposed(&view));
    const QPainterPath oldArrowPath = arrow->geometryPath();
    const QRectF oldArrowPaintBounds = oldArrowPath.boundingRect().adjusted(-4.0, -4.0, 4.0, 4.0);
    const QPoint start = view.mapFromScene(targetHandle->pos());
    const QPoint end = view.mapFromScene(scene.item(newTarget)->center());
    QCOMPARE(view.itemAt(start), targetHandle);
    QSignalSpy changedSpy(&scene, &QGraphicsScene::changed);
    QMouseEvent press(QEvent::MouseButtonPress, start, view.viewport()->mapToGlobal(start), Qt::LeftButton, Qt::LeftButton, Qt::NoModifier);
    QApplication::sendEvent(view.viewport(), &press);
    QMouseEvent move(QEvent::MouseMove, end, view.viewport()->mapToGlobal(end), Qt::NoButton, Qt::LeftButton, Qt::NoModifier);
    QApplication::sendEvent(view.viewport(), &move);
    QVERIFY(flowItem->previewing());
    QTest::qWait(20);
    QRectF invalidated;
    for (const auto &notification : changedSpy) {
        for (const QRectF &rect : notification.at(0).value<QList<QRectF>>())
            invalidated = invalidated.united(rect);
    }
    QVERIFY2(invalidated.contains(oldArrowPaintBounds), qPrintable(QStringLiteral("invalidated=%1,%2 %3x%4 oldArrow=%5,%6 %7x%8")
        .arg(invalidated.x()).arg(invalidated.y()).arg(invalidated.width()).arg(invalidated.height())
        .arg(oldArrowPaintBounds.x()).arg(oldArrowPaintBounds.y()).arg(oldArrowPaintBounds.width()).arg(oldArrowPaintBounds.height())));
    const QRectF newArrowPaintBounds = arrow->geometryPath().boundingRect().adjusted(-4.0, -4.0, 4.0, 4.0);
    QVERIFY(invalidated.contains(newArrowPaintBounds));
    const QImage preview = view.grab().toImage();
    view.viewport()->repaint();
    QCOMPARE(preview, view.grab().toImage());
    QVERIFY(arrow->geometryPath().pointAtPercent(0.5) != oldArrowPath.pointAtPercent(0.5));
    const QPainterPath previewArrowPath = arrow->geometryPath();
    const QPointF actualEnd = previewArrowPath.pointAtPercent(1.0);
    const QPointF localEnd = actualEnd - flowItem->center();
    QVERIFY2(std::abs(localEnd.x()) <= 60.1 && std::abs(localEnd.y()) <= 25.1
            && (std::abs(std::abs(localEnd.x()) - 60.0) < 0.75 || std::abs(std::abs(localEnd.y()) - 25.0) < 0.75),
        qPrintable(QStringLiteral("actual=%1,%2 flowCenter=%3,%4")
            .arg(actualEnd.x()).arg(actualEnd.y()).arg(flowItem->center().x()).arg(flowItem->center().y())));

    QMouseEvent release(QEvent::MouseButtonRelease, end, view.viewport()->mapToGlobal(end), Qt::LeftButton, Qt::NoButton, Qt::NoModifier);
    QApplication::sendEvent(view.viewport(), &release);
    QVERIFY(!flowItem->previewing());
    QCOMPARE(static_cast<const Flow *>(controller.document().find(flow))->endpoints().to, newTarget);
    QTest::qWait(20);
    const QImage reconnected = view.grab().toImage();
    view.viewport()->repaint();
    QCOMPARE(reconnected, view.grab().toImage());
}

void TestEditor::connectorEndpointCrossingRepaint()
{
    DocumentController controller;
    DiagramScene scene(&controller);
    scene.setGridVisible(false);
    const EntityId source = controller.createVariable(ElementKind::Variable, QPointF(-250.0, -250.0));
    const EntityId stock = controller.createVariable(ElementKind::Stock, QPointF());
    const EntityId newTarget = controller.createVariable(ElementKind::Stock, QPointF(250.0, 250.0));
    const EntityId connector = controller.createConnector(source, stock);
    auto *arrow = dynamic_cast<ArrowItem *>(scene.item(connector));
    arrow->setSelected(true);

    ControlPointHandle *targetHandle = nullptr;
    for (QGraphicsItem *item : scene.items()) {
        auto *handle = qgraphicsitem_cast<ControlPointHandle *>(item);
        if (handle && handle->routeId() == connector && handle->index() == -2)
            targetHandle = handle;
    }
    QVERIFY(targetHandle);
    DiagramView view(&scene);
    view.resize(800, 800);
    view.centerOn(QPointF());
    view.show();
    QVERIFY(QTest::qWaitForWindowExposed(&view));
    const QPoint start = view.mapFromScene(targetHandle->pos());
    const QPoint end = view.mapFromScene(scene.item(newTarget)->center());
    QCOMPARE(view.itemAt(start), targetHandle);
    QMouseEvent press(QEvent::MouseButtonPress, start, view.viewport()->mapToGlobal(start), Qt::LeftButton, Qt::LeftButton, Qt::NoModifier);
    QApplication::sendEvent(view.viewport(), &press);
    QMouseEvent move(QEvent::MouseMove, end, view.viewport()->mapToGlobal(end), Qt::NoButton, Qt::LeftButton, Qt::NoModifier);
    QApplication::sendEvent(view.viewport(), &move);
    QVERIFY(arrow->previewing());
    QTest::qWait(20);
    const QRectF previewBounds = arrow->sceneBoundingRect();
    QSignalSpy changedSpy(&scene, &QGraphicsScene::changed);

    QMouseEvent release(QEvent::MouseButtonRelease, end, view.viewport()->mapToGlobal(end), Qt::LeftButton, Qt::NoButton, Qt::NoModifier);
    QApplication::sendEvent(view.viewport(), &release);
    QVERIFY(!arrow->previewing());
    QCOMPARE(static_cast<const Connector *>(controller.document().find(connector))->to(), newTarget);
    QTest::qWait(20);
    QRectF invalidated;
    for (const auto &notification : changedSpy) {
        for (const QRectF &rect : notification.at(0).value<QList<QRectF>>())
            invalidated = invalidated.united(rect);
    }
    QVERIFY2(invalidated.contains(previewBounds), qPrintable(QStringLiteral("invalidated=%1,%2 %3x%4 preview=%5,%6 %7x%8")
        .arg(invalidated.x()).arg(invalidated.y()).arg(invalidated.width()).arg(invalidated.height())
        .arg(previewBounds.x()).arg(previewBounds.y()).arg(previewBounds.width()).arg(previewBounds.height())));
    const QImage restored = view.grab().toImage();
    view.viewport()->repaint();
    QCOMPARE(restored, view.grab().toImage());
}

void TestEditor::endpointTargetHighlight()
{
    DocumentController controller;
    DiagramScene scene(&controller);
    scene.setGridVisible(false);
    const EntityId source = controller.createVariable(ElementKind::Stock, QPointF());
    const EntityId first = controller.createVariable(ElementKind::Variable, QPointF(300.0, 0.0));
    const EntityId second = controller.createVariable(ElementKind::Stock, QPointF(300.0, 300.0));
    DiagramItem *sourceItem = scene.item(source);
    DiagramItem *firstItem = scene.item(first);
    DiagramItem *secondItem = scene.item(second);

    DiagramView view(&scene);
    view.resize(900, 700);
    view.centerOn(QPointF(150.0, 100.0));
    view.show();
    QVERIFY(QTest::qWaitForWindowExposed(&view));
    scene.setTool(DiagramScene::Tool::Connect);
    auto moveTo = [&view](const QPointF &scenePosition) {
        const QPoint point = view.mapFromScene(scenePosition);
        QMouseEvent move(QEvent::MouseMove, point, view.viewport()->mapToGlobal(point), Qt::NoButton, Qt::LeftButton, Qt::NoModifier);
        QApplication::sendEvent(view.viewport(), &move);
    };

    const QPoint start = view.mapFromScene(sourceItem->center());
    QMouseEvent press(QEvent::MouseButtonPress, start, view.viewport()->mapToGlobal(start), Qt::LeftButton, Qt::LeftButton, Qt::NoModifier);
    QApplication::sendEvent(view.viewport(), &press);
    moveTo(firstItem->center());
    QVERIFY(firstItem->isEndpointTargetHighlighted());
    QVERIFY(!firstItem->isSelected());
    QVERIFY(sourceItem->isSelected());
    QVERIFY(!sourceItem->isEndpointTargetHighlighted());
    QVERIFY(!secondItem->isEndpointTargetHighlighted());
    QTest::qWait(20);
    const QImage highlighted = view.grab().toImage();
    QVERIFY(itemColorCount(highlighted, view, firstItem, diagram_palette::EndpointTargetColor) > 0);

    moveTo(secondItem->center());
    QVERIFY(!firstItem->isEndpointTargetHighlighted());
    QVERIFY(secondItem->isEndpointTargetHighlighted());
    QVERIFY(!secondItem->isSelected());
    moveTo(QPointF(100.0, 250.0));
    QVERIFY(!firstItem->isEndpointTargetHighlighted());
    QVERIFY(!secondItem->isEndpointTargetHighlighted());
    QTest::qWait(20);
    const QImage cleared = view.grab().toImage();
    view.viewport()->repaint();
    QCOMPARE(cleared, view.grab().toImage());

    moveTo(firstItem->center());
    const QPoint end = view.mapFromScene(firstItem->center());
    QMouseEvent endPress(QEvent::MouseButtonPress, end, view.viewport()->mapToGlobal(end), Qt::LeftButton, Qt::LeftButton, Qt::NoModifier);
    QApplication::sendEvent(view.viewport(), &endPress);
    QMouseEvent release(QEvent::MouseButtonRelease, end, view.viewport()->mapToGlobal(end), Qt::LeftButton, Qt::NoButton, Qt::NoModifier);
    QApplication::sendEvent(view.viewport(), &release);
    QVERIFY(!firstItem->isEndpointTargetHighlighted());
    QVERIFY(!secondItem->isEndpointTargetHighlighted());

    scene.clearSelection();
    firstItem->setSelected(true);
    QTest::qWait(20);
    view.viewport()->repaint();
    const QImage selected = view.grab().toImage();
    QCOMPARE(itemColorCount(selected, view, firstItem, diagram_palette::EndpointTargetColor), 0);
    const QRect border = view.mapFromScene(firstItem->mapToScene(firstItem->shape().boundingRect()).boundingRect()).boundingRect();
    int selectionTintCount = 0;
    for (int y = border.top() - 1; y <= border.top() + 1; ++y) {
        for (int x = border.left(); x <= border.right(); ++x) {
            const QColor color = selected.pixelColor(x, y);
            selectionTintCount += color.blue() > color.red() && color.green() > color.red() ? 1 : 0;
        }
    }
    QVERIFY(selectionTintCount > 0);
}

void TestEditor::flowEndpointPreviewValidation()
{
    DocumentController controller;
    DiagramScene scene(&controller);
    scene.setGridVisible(false);
    const EntityId stock = controller.createVariable(ElementKind::Stock, QPointF());
    const EntityId variable = controller.createVariable(ElementKind::Variable, QPointF(300.0, 0.0));
    const EntityId cloud = controller.createCloud(QPointF(600.0, 0.0));
    DiagramItem *stockItem = scene.item(stock);
    DiagramItem *variableItem = scene.item(variable);
    DiagramItem *cloudItem = scene.item(cloud);

    DiagramView view(&scene);
    view.resize(900, 500);
    view.centerOn(QPointF(300.0, 0.0));
    view.show();
    QVERIFY(QTest::qWaitForWindowExposed(&view));
    scene.setTool(DiagramScene::Tool::AddFlow);
    const auto rubberLineCount = [&scene]() {
        int count = 0;
        for (QGraphicsItem *item : scene.items()) {
            if (dynamic_cast<QGraphicsLineItem *>(item))
                ++count;
        }
        return count;
    };
    const auto before = std::distance(controller.document().elements().begin(), controller.document().elements().end());

    QPoint point = view.mapFromScene(variableItem->center());
    QMouseEvent press(QEvent::MouseButtonPress, point, view.viewport()->mapToGlobal(point),
        Qt::LeftButton, Qt::LeftButton, Qt::NoModifier);
    QApplication::sendEvent(view.viewport(), &press);
    QCOMPARE(rubberLineCount(), 0);
    QMouseEvent release(QEvent::MouseButtonRelease, point, view.viewport()->mapToGlobal(point),
        Qt::LeftButton, Qt::NoButton, Qt::NoModifier);
    QApplication::sendEvent(view.viewport(), &release);
    QCOMPARE(std::distance(controller.document().elements().begin(), controller.document().elements().end()), before);

    point = view.mapFromScene(stockItem->center());
    QMouseEvent stockPress(QEvent::MouseButtonPress, point, view.viewport()->mapToGlobal(point),
        Qt::LeftButton, Qt::LeftButton, Qt::NoModifier);
    QApplication::sendEvent(view.viewport(), &stockPress);
    QCOMPARE(rubberLineCount(), 1);
    point = view.mapFromScene(variableItem->center());
    QMouseEvent move(QEvent::MouseMove, point, view.viewport()->mapToGlobal(point),
        Qt::NoButton, Qt::LeftButton, Qt::NoModifier);
    QApplication::sendEvent(view.viewport(), &move);
    QVERIFY(!variableItem->isEndpointTargetHighlighted());
    QVERIFY(!cloudItem->isEndpointTargetHighlighted());
    QMouseEvent invalidRelease(QEvent::MouseButtonPress, point, view.viewport()->mapToGlobal(point),
        Qt::LeftButton, Qt::LeftButton, Qt::NoModifier);
    QApplication::sendEvent(view.viewport(), &invalidRelease);
    QCOMPARE(rubberLineCount(), 0);
    QCOMPARE(std::distance(controller.document().elements().begin(), controller.document().elements().end()), before);
    QCOMPARE(scene.tool(), DiagramScene::Tool::AddFlow);

    point = view.mapFromScene(stockItem->center());
    QMouseEvent validPress(QEvent::MouseButtonPress, point, view.viewport()->mapToGlobal(point),
        Qt::LeftButton, Qt::LeftButton, Qt::NoModifier);
    QApplication::sendEvent(view.viewport(), &validPress);
    point = view.mapFromScene(cloudItem->center());
    QMouseEvent validMove(QEvent::MouseMove, point, view.viewport()->mapToGlobal(point),
        Qt::NoButton, Qt::LeftButton, Qt::NoModifier);
    QApplication::sendEvent(view.viewport(), &validMove);
    QVERIFY(cloudItem->isEndpointTargetHighlighted());
    QMouseEvent validRelease(QEvent::MouseButtonPress, point, view.viewport()->mapToGlobal(point),
        Qt::LeftButton, Qt::LeftButton, Qt::NoModifier);
    QApplication::sendEvent(view.viewport(), &validRelease);
    QVERIFY(!cloudItem->isEndpointTargetHighlighted());
    QVERIFY(controller.document().findByName("Flow1"));
}

void TestEditor::connectorMoveRepaint()
{
    DocumentController controller;
    DiagramScene scene(&controller);
    scene.setGridVisible(false);
    const EntityId stock = controller.createVariable(ElementKind::Stock, QPointF(0.0, 0.0));
    const EntityId cloud = controller.createCloud(QPointF(200.0, 0.0));
    const EntityId flow = controller.createFlow(stock, cloud);
    const EntityId auxiliary = controller.createVariable(ElementKind::Variable, QPointF(0.0, 300.0));
    const EntityId connector = controller.createConnector(auxiliary, flow);
    auto *arrow = dynamic_cast<ArrowItem *>(scene.item(connector));
    auto *flowItem = dynamic_cast<FlowItem *>(scene.item(flow));
    DiagramView view(&scene);
    view.resize(640, 480);
    view.centerOn(100.0, 100.0);
    view.show();
    QVERIFY(QTest::qWaitForWindowExposed(&view));
    QTest::qWait(20);
    const QImage before = view.grab().toImage();
    const QColor background(250, 250, 250);
    QVector<QPoint> samples;
    int painted = 0;
    for (int index = 1; index < 9; ++index) {
        const QPoint sample = view.mapFromScene(arrow->geometryPath().pointAtPercent(index / 10.0));
        samples.append(sample);
        painted += before.pixelColor(sample) != background ? 1 : 0;
    }
    QVERIFY(painted > 0);

    const QPointF oldFlowCenter = flowItem->center();
    controller.moveElements({{stock, QPointF(-200.0, -200.0)}});
    QTest::qWait(20);
    QVERIFY(QLineF(flowItem->center(), oldFlowCenter).length() > 1.0);
    const QImage after = view.grab().toImage();
    for (const QPoint &sample : samples) {
        QVERIFY2(after.pixelColor(sample) == background,
            qPrintable(QStringLiteral("sample=%1,%2 color=%3").arg(sample.x()).arg(sample.y())
                .arg(after.pixelColor(sample).name())));
    }
}

void TestEditor::connectorDragSelectionRepaint()
{
    DocumentController controller;
    DiagramScene scene(&controller);
    scene.setGridVisible(false);
    const EntityId susceptible = controller.createVariable(ElementKind::Stock, QPointF(-60.0, 160.0));
    const EntityId infectious = controller.createVariable(ElementKind::Stock, QPointF(240.0, 180.0));
    const EntityId flow = controller.createFlow(susceptible, infectious);
    const EntityId connector = controller.createConnector(infectious, flow);
    auto *arrow = dynamic_cast<ArrowItem *>(scene.item(connector));
    Route route = defaultConnectorRoute();
    route.manual = true;
    route.controlPoints = {{0.44, 95.7873751542345}};
    controller.setRoute(connector, route);
    arrow->setSelected(true);
    QCOMPARE(arrow->route().controlPoints.size(), std::size_t(1));

    DiagramView view(&scene);
    view.resize(640, 480);
    view.centerOn(120.0, 80.0);
    view.show();
    QVERIFY(QTest::qWaitForWindowExposed(&view));
    QTest::qWait(20);
    const QPoint start = view.mapFromScene(arrow->geometryPath().pointAtPercent(0.25));
    const QPoint middle = start + QPoint(140.0, 100.0);
    const QPoint end = start + QPoint(-100.0, 70.0);
    QMouseEvent press(QEvent::MouseButtonPress, start, view.viewport()->mapToGlobal(start), Qt::LeftButton, Qt::LeftButton, Qt::NoModifier);
    QApplication::sendEvent(view.viewport(), &press);
    QMouseEvent move(QEvent::MouseMove, middle, view.viewport()->mapToGlobal(middle), Qt::NoButton, Qt::LeftButton, Qt::NoModifier);
    QApplication::sendEvent(view.viewport(), &move);
    QTest::qWait(20);
    const QImage dragged = view.grab().toImage();
    view.viewport()->repaint();
    const QImage cleanlyRepainted = view.grab().toImage();
    QCOMPARE(dragged, cleanlyRepainted);
    for (QGraphicsItem *item : scene.items()) {
        const auto *handle = qgraphicsitem_cast<ControlPointHandle *>(item);
        if (handle && handle->routeId() == connector)
            QVERIFY(!handle->isVisible());
    }

    QMouseEvent reverseMove(QEvent::MouseMove, end, view.viewport()->mapToGlobal(end), Qt::NoButton, Qt::LeftButton, Qt::NoModifier);
    QApplication::sendEvent(view.viewport(), &reverseMove);
    QTest::qWait(20);
    QMouseEvent release(QEvent::MouseButtonRelease, end, view.viewport()->mapToGlobal(end), Qt::LeftButton, Qt::NoButton, Qt::NoModifier);
    QApplication::sendEvent(view.viewport(), &release);
    QTest::qWait(20);
    const QImage after = view.grab().toImage();
    view.viewport()->repaint();
    const QImage afterRepaint = view.grab().toImage();
    QCOMPARE(after, afterRepaint);
}

void TestEditor::rubberBandReverseRepaint()
{
    MainWindow window;
    auto *scene = window.findChild<DiagramScene *>();
    auto *viewPointer = window.findChild<DiagramView *>();
    QVERIFY(scene && viewPointer);
    DiagramView &view = *viewPointer;
    scene->setGridVisible(false);
    for (QDockWidget *dock : window.findChildren<QDockWidget *>())
        dock->hide();
    view.setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    view.setVerticalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    window.resize(1000, 800);
    window.show();
    QVERIFY(QTest::qWaitForWindowExposed(&window));
    QTest::qWait(20);
    const QImage before = view.grab().toImage();
    PaintRegionRecorder recorder;
    view.viewport()->installEventFilter(&recorder);
    auto *selectionFrame = view.findChild<QFrame *>(QStringLiteral("selectionFrame"));
    QVERIFY(selectionFrame);
    auto sendMouse = [&view](QEvent::Type type, const QPoint &point, Qt::MouseButton button, Qt::MouseButtons buttons) {
        QMouseEvent event(type, point, view.viewport()->mapToGlobal(point), button, buttons, Qt::NoModifier);
        QApplication::sendEvent(view.viewport(), &event);
    };
    sendMouse(QEvent::MouseButtonPress, QPoint(400, 300), Qt::LeftButton, Qt::LeftButton);
    sendMouse(QEvent::MouseMove, QPoint(100, 100), Qt::NoButton, Qt::LeftButton);
    const QRect expandedBand = selectionFrame->geometry();
    QVERIFY(!expandedBand.isEmpty());
    QTest::qWait(20);
    const QImage expandedImage = view.grab().toImage();
    int selectionPixels = 0;
    const QRect expandedArea = expandedBand.intersected(expandedImage.rect());
    for (int y = expandedArea.top(); y <= expandedArea.bottom(); ++y) {
        for (int x = expandedArea.left(); x <= expandedArea.right(); ++x)
            selectionPixels += expandedImage.pixelColor(x, y) == diagram_palette::SelectionColor ? 1 : 0;
    }
    if (QGuiApplication::platformName() == QStringLiteral("windows"))
        QVERIFY(selectionPixels > 0);
    recorder.region = QRegion();
    sendMouse(QEvent::MouseMove, QPoint(200, 200), Qt::NoButton, Qt::LeftButton);
    QTest::qWait(20);
    QVERIFY(selectionFrame->isVisible());
    QCOMPARE(selectionFrame->geometry(), QRect(200, 200, 201, 101));
    if (QGuiApplication::platformName() == QStringLiteral("windows"))
        QVERIFY(recorder.region.contains(expandedBand));
    const QImage reversed = view.grab().toImage();
    view.viewport()->repaint();
    QCOMPARE(reversed, view.grab().toImage());
    sendMouse(QEvent::MouseButtonRelease, QPoint(200, 200), Qt::LeftButton, Qt::NoButton);
    QVERIFY(!selectionFrame->isVisible());
    const QImage after = view.grab().toImage();
    QCOMPARE(after, before);
}

void TestEditor::automaticAndRelativeRoutePoints()
{
    DocumentController controller;
    DiagramScene scene(&controller);
    const EntityId stock = controller.createVariable(ElementKind::Stock, QPointF(0.0, 0.0));
    const EntityId auxiliary = controller.createVariable(ElementKind::Variable, QPointF(400.0, 0.0));
    const EntityId connector = controller.createConnector(stock, auxiliary);
    auto *defaultArrow = dynamic_cast<ArrowItem *>(scene.item(connector));
    defaultArrow->setSelected(true);
    int automaticHandles = 0;
    for (QGraphicsItem *item : scene.items()) {
        const auto *handle = qgraphicsitem_cast<ControlPointHandle *>(item);
        if (handle && handle->isVisible() && handle->routeId() == connector
            && handle->role() == ControlPointHandle::Role::ControlPoint)
            ++automaticHandles;
    }
    QCOMPARE(automaticHandles, 1);
    const Route cShape = controller.document().view(kDefaultViewId).route(connector);
    QCOMPARE(cShape.controlPoints.size(), std::size_t(1));
    QCOMPARE(cShape.controlPoints.front().relative.x, 0.5);
    QCOMPARE(cShape.controlPoints.front().relative.y, -50.0);
    QVERIFY(cShape.controlPoints.front().automatic);
    for (QGraphicsItem *item : scene.items()) {
        auto *handle = qgraphicsitem_cast<ControlPointHandle *>(item);
        if (handle && handle->isVisible() && handle->routeId() == connector && handle->index() == 0) {
            handle->setPos(handle->pos() + QPointF(10.0, 10.0));
            break;
        }
    }
    for (const RoutePoint &point : defaultArrow->route().controlPoints)
        QVERIFY(!point.automatic);
    controller.setRoute(connector, cShape);
    defaultArrow->setSelected(false);

    Route route;
    route.mode = RouteMode::Orthogonal;
    controller.setRoute(connector, route);
    scene.rerouteAll();
    auto *arrow = dynamic_cast<ArrowItem *>(scene.item(connector));
    QVERIFY(!arrow->route().controlPoints.empty());
    for (const RoutePoint &point : arrow->route().controlPoints) {
        QVERIFY(point.automatic);
        QVERIFY(point.relative.x >= 0.0 && point.relative.x <= 1.0);
        const QPointF absolute = arrow->scenePoint(point);
        QCOMPARE(arrow->routePointFromScene(absolute).relative, point.relative);
    }
    arrow->setSelected(true);
    for (QGraphicsItem *item : scene.items()) {
        const auto *handle = qgraphicsitem_cast<ControlPointHandle *>(item);
        if (handle && handle->routeId() == connector && handle->role() == ControlPointHandle::Role::ControlPoint)
            QVERIFY(!handle->isVisible());
    }

    scene.setSelectedRouteMode(RouteMode::Bezier);
    const auto manualPoints = controller.document().view(kDefaultViewId).route(connector).controlPoints;
    QCOMPARE(manualPoints.size(), std::size_t(1));
    for (const RoutePoint &point : manualPoints)
        QVERIFY(!point.automatic);
}

void TestEditor::spatialIndexAndRouter()
{
    ObstacleIndex index;
    index.upsert(3, QRectF(80.0, -20.0, 40.0, 40.0));
    index.upsert(4, QRectF(80.0, 200.0, 40.0, 40.0));
    QCOMPARE(index.query(QRectF(70.0, -30.0, 60.0, 60.0)).size(), 1);
    index.upsert(3, QRectF(300.0, 300.0, 40.0, 40.0));
    QVERIFY(index.query(QRectF(70.0, -30.0, 60.0, 60.0)).isEmpty());
    index.remove(4);
    QVERIFY(index.query(QRectF(70.0, 190.0, 60.0, 60.0)).isEmpty());

    index.clear();
    index.upsert(3, QRectF(80.0, -20.0, 40.0, 40.0));
    OrthogonalRouter router;
    const Route route = router.route(QPointF(0.0, 0.0), QPointF(200.0, 0.0), 1, 2, index);
    QVERIFY(!route.controlPoints.empty());
    QVector<QPointF> points {QPointF(0.0, 0.0)};
    for (const RoutePoint &point : route.controlPoints)
        points.append(QPointF(point.relative.x, point.relative.y));
    points.append(QPointF(200.0, 0.0));
    QPainterPath path(points.front());
    for (int i = 1; i < points.size(); ++i)
        path.lineTo(points[i]);
    const QRectF obstacle(80.0, -20.0, 40.0, 40.0);
    const QLineF edges[] = {
        QLineF(obstacle.topLeft(), obstacle.topRight()), QLineF(obstacle.topRight(), obstacle.bottomRight()),
        QLineF(obstacle.bottomRight(), obstacle.bottomLeft()), QLineF(obstacle.bottomLeft(), obstacle.topLeft())};
    bool collision = false;
    for (int i = 1; i < points.size() && !collision; ++i) {
        const QLineF segment(points[i - 1], points[i]);
        for (const QLineF &edge : edges) {
            QPointF intersection;
#if QT_VERSION >= QT_VERSION_CHECK(5, 14, 0)
            const QLineF::IntersectType intersectionType = segment.intersects(edge, &intersection);
#else
            const QLineF::IntersectType intersectionType = segment.intersect(edge, &intersection);
#endif
            if (intersectionType == QLineF::BoundedIntersection) {
                collision = true;
                break;
            }
        }
    }
    QVERIFY(!collision);
}

void TestEditor::equationEditor()
{
    EquationEditor editor;
    editor.show();
    QVERIFY(QTest::qWaitForWindowExposed(&editor));
    editor.setFocus();
    editor.setCompletionWords({QStringLiteral("Population"), QStringLiteral("Flow"), QStringLiteral("Observed Data"),
        QStringLiteral("A+B")});
    QSignalSpy finishedSpy(&editor, &EquationEditor::editingFinished);
    QTest::keyClicks(&editor, "Pop");
    QTRY_VERIFY(QApplication::activePopupWidget());
    QTest::keyClick(&editor, Qt::Key_Tab);
    QCOMPARE(editor.text(), QStringLiteral("Population"));
    QTRY_VERIFY(!QApplication::activePopupWidget());
    QCOMPARE(finishedSpy.count(), 0);

    editor.clear();
    QTest::keyClicks(&editor, "EX");
    QTRY_VERIFY(QApplication::activePopupWidget());
    QTest::keyClick(&editor, Qt::Key_Enter);
    QCOMPARE(editor.text(), QStringLiteral("EXP"));
    QTRY_VERIFY(!QApplication::activePopupWidget());
    QCOMPARE(finishedSpy.count(), 0);

    editor.clear();
    QTest::keyClicks(&editor, "RANDOM NO");
    QTRY_VERIFY(QApplication::activePopupWidget());
    QTest::keyClick(&editor, Qt::Key_Tab);
    QCOMPARE(editor.text(), QStringLiteral("RANDOM NORMAL"));
    QTRY_VERIFY(!QApplication::activePopupWidget());
    QCOMPARE(finishedSpy.count(), 0);
    QTest::keyClick(&editor, Qt::Key_Return);
    QCOMPARE(finishedSpy.count(), 1);

    editor.clear();
    QTest::keyClicks(&editor, "Obs");
    QTRY_VERIFY(QApplication::activePopupWidget());
    QTest::keyClick(&editor, Qt::Key_Tab);
    QCOMPARE(editor.text(), QStringLiteral("Observed Data"));
    QTRY_VERIFY(!QApplication::activePopupWidget());
    editor.clear();
    QTest::keyClicks(&editor, "\"A");
    QTRY_VERIFY(QApplication::activePopupWidget());
    QTest::keyClick(&editor, Qt::Key_Enter);
    QCOMPARE(editor.text(), QStringLiteral("\"A+B\""));
    QTRY_VERIFY(!QApplication::activePopupWidget());
}

void TestEditor::semanticHighlighting()
{
    Document document;
    const EntityId stock = document.createVariable(kDefaultViewId, ElementKind::Stock);
    document.rename(stock, QStringLiteral("Stock Name"));
    document.setInitialEquation(stock, QStringLiteral("0"));
    const EntityId cloud = document.createCloud(kDefaultViewId);
    const EntityId flow = document.createFlow(kDefaultViewId, stock, cloud);
    document.rename(flow, QStringLiteral("Flow Name"));
    const EntityId variable = document.createVariable(kDefaultViewId, ElementKind::Variable);
    document.rename(variable, QStringLiteral("Variable Name"));
    document.setEquation(variable, QStringLiteral("Stock Name"));
    const EntityId constant = document.createVariable(kDefaultViewId, ElementKind::Variable);
    document.rename(constant, QStringLiteral("Rate"));
    document.setEquation(constant, QStringLiteral("2"));
    const EntityId lookup = document.createLookup(kDefaultViewId);
    document.rename(lookup, QStringLiteral("Lookup Name"));
    const EntityId data = document.createVariable(kDefaultViewId, ElementKind::Data);
    document.rename(data, QStringLiteral("Data Name"));
    document.setEquation(data, QStringLiteral("1"));
    MacroDefinitionData macro;
    macro.displayName = QStringLiteral("Macro Name");
    macro.parameters = {{"x", {}}};
    macro.equations = {{"Macro Name", "x"}};
    QVERIFY(document.defineMacro(macro));

    const QString source = QStringLiteral("Stock Name + Variable Name + Rate + Flow Name + "
        "Lookup Name + Data Name + Macro Name(1) + RANDOM BETA(0,100,2,3,10,2,0) + 42");
    QTextDocument textDocument;
    textDocument.setPlainText(source);
    EquationHighlighter highlighter(&textDocument);
    highlighter.setDocument(document);
    const QVector<QPair<QString, QColor>> expected {
        {QStringLiteral("Stock Name"), QColor(37, 99, 235)},
        {QStringLiteral("Variable Name"), QColor(5, 150, 105)},
        {QStringLiteral("Rate"), QColor(217, 119, 6)},
        {QStringLiteral("Flow Name"), QColor(13, 148, 136)},
        {QStringLiteral("Lookup Name"), QColor(202, 138, 4)},
        {QStringLiteral("Data Name"), QColor(8, 145, 178)},
        {QStringLiteral("Macro Name"), QColor(192, 38, 211)},
        {QStringLiteral("RANDOM BETA"), QColor(79, 70, 229)},
        {QStringLiteral("42"), QColor(180, 83, 9)}
    };
    for (const auto &entry : expected) {
        const int position = source.indexOf(entry.first);
        QVERIFY(position >= 0);
        QCOMPARE(syntaxColorAt(textDocument, position + entry.first.size() / 2), entry.second);
    }
    QCOMPARE(syntaxColorAt(textDocument, source.indexOf(QStringLiteral("42")) - 2), QColor(124, 58, 237));

    EquationEditor editor;
    QStringList words;
    for (const ModelElement &element : document.model().elements())
        words.push_back(element.displayName());
    for (const MacroDefinition &entry : document.macros())
        words.push_back(entry.displayName());
    editor.setCompletionWords(words);
    editor.setDocument(document);
    auto *completer = editor.findChild<QCompleter *>();
    QVERIFY(completer);
    for (const auto &entry : expected) {
        if (entry.first == QStringLiteral("42"))
            continue;
        const QString completion = entry.first;
        bool found = false;
        for (int row = 0; row < completer->completionModel()->rowCount(); ++row) {
            const QModelIndex index = completer->completionModel()->index(row, 0);
            if (index.data().toString() != completion)
                continue;
            found = true;
            QCOMPARE(index.data(Qt::ForegroundRole).value<QColor>(), entry.second);
        }
        QVERIFY2(found, qPrintable(completion));
    }
}

void TestEditor::clipboardOperations()
{
    DocumentController controller;
    DiagramScene scene(&controller);
    const EntityId stock = controller.createVariable(ElementKind::Stock, QPointF());
    const EntityId auxiliary = controller.createVariable(ElementKind::Variable, QPointF(100.0, 0.0));
    controller.setInitialEquation(stock, QStringLiteral("100"));
    const EntityId connector = controller.createConnector(stock, auxiliary);
    QCOMPARE(controller.copyElements({stock}).elements.size(), std::size_t(1));
    const ClipboardData clipboard = controller.copyElements({stock, auxiliary, connector});
    QCOMPARE(clipboard.elements.size(), std::size_t(3));
    const auto pasted = controller.pasteClipboard(clipboard, QPointF(20.0, 20.0));
    QCOMPARE(pasted.size(), std::size_t(3));
    QCOMPARE(controller.document().view(kDefaultViewId).position(pasted[0]), Vec2({20.0, 20.0}));
    controller.undoStack().undo();
    QVERIFY(controller.document().find(connector));
    for (EntityId id : pasted)
        QVERIFY(controller.document().find(id) == nullptr);
    controller.undoStack().redo();
    for (EntityId id : pasted)
        QVERIFY(controller.document().find(id));

    const EntityId cloud = controller.createCloud(QPointF(300.0, 0.0));
    const EntityId flow = controller.createFlow(stock, cloud);
    QVERIFY(controller.copyElements({flow}).empty());
    const ClipboardData flowClipboard = controller.copyElements({stock, cloud, flow});
    QCOMPARE(flowClipboard.elements.size(), std::size_t(3));
    DocumentController other;
    QCOMPARE(other.pasteClipboard(flowClipboard, QPointF()).size(), std::size_t(3));
}

void TestEditor::modelPanelSearchAndSorting()
{
    RecentFiles recent;
    for (int index = 0; index < 10; ++index)
        recent.add(QStringLiteral("R:/model%1.xmile").arg(index));
    QCOMPARE(recent.files().size(), 8);
    QCOMPARE(recent.files().front(), QStringLiteral("R:/model9.xmile"));
    recent.add(QStringLiteral("R:/model8.xmile"));
    QCOMPARE(recent.files().front(), QStringLiteral("R:/model8.xmile"));
    QCOMPARE(recent.files().size(), 8);

    DocumentController controller;
    DiagramScene scene(&controller);
    const EntityId zeta = controller.createVariable(ElementKind::Stock, QPointF());
    const EntityId alpha = controller.createVariable(ElementKind::Stock, QPointF(100.0, 100.0));
    controller.renameElement(zeta, QStringLiteral("Zeta"));
    controller.renameElement(alpha, QStringLiteral("Alpha"));
    const EntityId variable = controller.createVariable(ElementKind::Variable, QPointF(200.0, 0.0));
    const EntityId lookup = controller.createLookup(QPointF(300.0, 0.0));
    const EntityId data = controller.createVariable(ElementKind::Data, QPointF(400.0, 0.0));
    const EntityId cloud = controller.createCloud(QPointF(500.0, 0.0));
    const EntityId flow = controller.createFlow(alpha, cloud);
    const EntityId arrow = controller.createConnector(variable, alpha);
    const EntityId comment = controller.createComment(QStringLiteral("Note"), QPointF(600.0, 0.0));
    QVERIFY(lookup && data && flow && arrow && comment);
    MacroDefinitionData unusedMacro;
    unusedMacro.displayName = "Unused Macro";
    unusedMacro.equations = {{"Unused Macro", "1"}};
    QVERIFY(controller.defineMacro(unusedMacro));

    ModelPanel panel(&controller);
    panel.resize(400, 600);
    panel.show();
    QVERIFY(QTest::qWaitForWindowExposed(&panel));
    QTreeWidget *tree = panel.findChild<QTreeWidget *>(QStringLiteral("modelTree"));
    QLineEdit *filter = panel.findChild<QLineEdit *>(QStringLiteral("modelFilter"));
    QVERIFY(tree && filter);
    QCOMPARE(panel.layout()->contentsMargins(), QMargins(5, 5, 5, 5));
    QCOMPARE(panel.layout()->spacing(), 5);
    QCOMPARE(tree->geometry().top() - filter->geometry().bottom() - 1, 5);
    QCOMPARE(tree->topLevelItemCount(), 7);
    const QStringList expectedCategories {QStringLiteral("Stocks"), QStringLiteral("Flows"), QStringLiteral("Variables"),
        QStringLiteral("Lookups"), QStringLiteral("Data"), QStringLiteral("Macros")};
    for (int index = 0; index < expectedCategories.size(); ++index)
        QVERIFY(tree->topLevelItem(index)->text(0).startsWith(expectedCategories[index]));
    QTreeWidgetItem *stocks = nullptr;
    int stocksRow = -1;
    for (int index = 0; index < tree->topLevelItemCount(); ++index) {
        if (tree->topLevelItem(index)->text(0).startsWith(QStringLiteral("Stocks"))) {
            stocks = tree->topLevelItem(index);
            stocksRow = index;
        }
    }
    QVERIFY(stocks);
    QCOMPARE(stocks->childCount(), 2);
    QCOMPARE(stocks->child(0)->text(0), QString("Alpha"));
    QCOMPARE(stocks->child(1)->text(0), QString("Zeta"));
    controller.renameElement(alpha, QStringLiteral("Zulu"));
    QCOMPARE(stocks->child(0)->text(0), QString("Zeta"));
    QCOMPARE(stocks->child(1)->text(0), QString("Zulu"));
    controller.renameElement(alpha, QStringLiteral("Alpha"));
    QCOMPARE(stocks->child(0)->text(0), QString("Alpha"));
    QCOMPARE(stocks->child(1)->text(0), QString("Zeta"));
    controller.removeElements({zeta});
    QCOMPARE(stocks->childCount(), 1);
    controller.undoStack().undo();
    QCOMPARE(stocks->childCount(), 2);
    QCOMPARE(stocks->child(1)->text(0), QString("Zeta"));
    const QList<QTreeWidgetItem *> macros = tree->findItems(QStringLiteral("Unused Macro (0/1)"), Qt::MatchExactly | Qt::MatchRecursive, 0);
    QCOMPARE(macros.size(), 1);
    for (int index = 0; index < tree->topLevelItemCount(); ++index) {
        const QString title = tree->topLevelItem(index)->text(0);
        QVERIFY(!title.startsWith(QStringLiteral("Comments")) && !title.startsWith(QStringLiteral("Arrows"))
            && !title.startsWith(QStringLiteral("Clouds")));
    }

    QVector<EntityId> activated;
    connect(&panel, &ModelPanel::elementActivated, &panel, [&activated](EntityId id) {
        activated.push_back(id);
    });
    const QModelIndex alphaIndex = tree->model()->index(0, 0, tree->model()->index(stocksRow, 0));
    QVERIFY(alphaIndex.isValid());
    QTest::mouseClick(tree->viewport(), Qt::LeftButton, Qt::NoModifier, tree->visualRect(alphaIndex).center());
    QTest::mouseDClick(tree->viewport(), Qt::LeftButton, Qt::NoModifier, tree->visualRect(alphaIndex).center());
    QCOMPARE(activated.size(), 1);
    QCOMPARE(activated.front(), alpha);

    int editorActivations = 0;
    connect(&panel, &ModelPanel::formulaEditorRequested, &panel, [&editorActivations](EntityId) { ++editorActivations; });
    connect(&panel, &ModelPanel::lookupActivated, &panel, [&editorActivations](EntityId) { ++editorActivations; });
    connect(&panel, &ModelPanel::dataActivated, &panel, [&editorActivations](EntityId) { ++editorActivations; });
    connect(&panel, &ModelPanel::macroActivated, &panel, [&editorActivations](const MacroSignature &) { ++editorActivations; });
    const auto doubleClickElement = [&tree](const DocumentElement *element) {
        const auto *model = dynamic_cast<const ModelElement *>(element);
        const QList<QTreeWidgetItem *> matches = tree->findItems(model->displayName(),
            Qt::MatchExactly | Qt::MatchRecursive, 0);
        QVERIFY(matches.size() == 1);
        tree->scrollToItem(matches.front());
        QApplication::processEvents();
        const QModelIndex index = tree->model()->index(matches.front()->parent()->indexOfChild(matches.front()), 0,
            tree->model()->index(tree->indexOfTopLevelItem(matches.front()->parent()), 0));
        QVERIFY(index.isValid());
        const QPoint center = tree->visualRect(index).center();
        QVERIFY(tree->visualRect(index).isValid());
        QTest::mouseClick(tree->viewport(), Qt::LeftButton, Qt::NoModifier, center);
        QTest::mouseDClick(tree->viewport(), Qt::LeftButton, Qt::NoModifier, center);
    };
    doubleClickElement(controller.document().find(lookup));
    doubleClickElement(controller.document().find(data));
    QCOMPARE(activated, (QVector<EntityId> {alpha, lookup, data}));
    QCOMPARE(editorActivations, 0);
    tree->scrollToItem(macros.front());
    QApplication::processEvents();
    const QModelIndex macroIndex = tree->model()->index(macros.front()->parent()->indexOfChild(macros.front()), 0,
        tree->model()->index(tree->indexOfTopLevelItem(macros.front()->parent()), 0));
    QTest::mouseClick(tree->viewport(), Qt::LeftButton, Qt::NoModifier, tree->visualRect(macroIndex).center());
    QTest::mouseDClick(tree->viewport(), Qt::LeftButton, Qt::NoModifier, tree->visualRect(macroIndex).center());
    QCOMPARE(activated.size(), 3);
    QCOMPARE(editorActivations, 0);

    const auto visibleCategories = [&tree]() {
        QVector<QTreeWidgetItem *> result;
        for (int index = 0; index < tree->topLevelItemCount(); ++index) {
            QTreeWidgetItem *item = tree->topLevelItem(index);
            if (!item->isHidden())
                result.push_back(item);
        }
        return result;
    };
    filter->setText(QStringLiteral("alp"));
    QCOMPARE(visibleCategories().size(), 1);
    QCOMPARE(visibleCategories().front()->childCount(), 2);
    QVERIFY(!visibleCategories().front()->child(0)->isHidden());
    QVERIFY(visibleCategories().front()->child(1)->isHidden());
    QCOMPARE(visibleCategories().front()->child(0)->text(0), QString("Alpha"));
    filter->setText(QStringLiteral("note"));
    QCOMPARE(visibleCategories().size(), 0);
    filter->clear();
    QCOMPARE(visibleCategories().size(), 6);
    QCOMPARE(scene.findElements(QStringLiteral("alp")).front(), alpha);

    DocumentController emptyController;
    ModelPanel emptyPanel(&emptyController);
    auto *emptyTree = emptyPanel.findChild<QTreeWidget *>(QStringLiteral("modelTree"));
    QCOMPARE(emptyTree->topLevelItemCount(), 7);
    for (int index = 0; index < emptyTree->topLevelItemCount(); ++index)
        QVERIFY(emptyTree->topLevelItem(index)->isHidden());
}

void TestEditor::modelPanelContextActions()
{
    MainWindow window;
    window.resize(1000, 800);
    window.show();
    QVERIFY(QTest::qWaitForWindowExposed(&window));
    QTimer::singleShot(10000, &window, []() {
        if (auto *menu = QApplication::activePopupWidget())
            menu->close();
        if (auto *dialog = QApplication::activeModalWidget())
            dialog->close();
    });
    auto *controller = window.findChild<DocumentController *>();
    auto *scene = window.findChild<DiagramScene *>();
    auto *tree = window.findChild<QTreeWidget *>(QStringLiteral("modelTree"));
    auto *lockAction = window.findChild<QAction *>(QStringLiteral("lockAction"));
    QVERIFY(controller && scene && tree && lockAction);
    const EntityId stock = controller->createVariable(ElementKind::Stock, QPointF());
    const EntityId lookup = controller->createLookup(QPointF(200.0, 0.0));
    const EntityId data = controller->createVariable(ElementKind::Data, QPointF(400.0, 0.0));
    MacroDefinitionData macro;
    macro.displayName = "Menu Macro";
    macro.equations = {{"Menu Macro", "1"}};
    QVERIFY(controller->defineMacro(macro));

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
    const auto checkMenu = [&window, tree, lockAction](QTreeWidgetItem *item, bool editor, bool remove,
                               bool newLookup = false) {
        bool checked = false;
        QTimer::singleShot(50, &window, [&, item, editor, remove, newLookup]() {
            auto *menu = qobject_cast<QMenu *>(QApplication::activePopupWidget());
            if (!menu)
                return;
            checked = true;
            const bool hasEditor = menu->findChild<QAction *>(QStringLiteral("editElementAction")) != nullptr;
            const bool hasRemove = menu->findChild<QAction *>(QStringLiteral("deleteElementAction")) != nullptr;
            const bool hasNewLookup = menu->findChild<QAction *>(QStringLiteral("newLookupAction")) != nullptr;
            const bool hasLock = menu->actions().contains(lockAction);
            menu->close();
            QVERIFY2(hasEditor == editor, qPrintable(QStringLiteral("%1: editor=%2 expected=%3")
                .arg(item ? item->text(0) : QStringLiteral("blank")).arg(hasEditor).arg(editor)));
            QCOMPARE(hasRemove, remove);
            QCOMPARE(hasNewLookup, newLookup);
            QVERIFY(hasLock);
        });
        const QPoint position = item ? tree->visualItemRect(item).center()
            : QPoint(tree->viewport()->width() - 3, tree->viewport()->height() - 3);
        if (item) {
            tree->scrollToItem(item);
        } else {
            window.findChild<QLineEdit *>(QStringLiteral("modelFilter"))->setText(
                QStringLiteral("__no_matching_definition__"));
        }
        QApplication::processEvents();
        const QPoint scrolledPosition = item ? tree->visualItemRect(item).center() : position;
        if (item) {
            const QTreeWidgetItem *hit = tree->itemAt(scrolledPosition);
            QVERIFY2(hit == item, qPrintable(QStringLiteral("Expected %1, hit %2 at %3,%4")
                .arg(item->text(0), hit ? hit->text(0) : QStringLiteral("none"))
                .arg(scrolledPosition.x()).arg(scrolledPosition.y())));
        } else {
            QVERIFY(!tree->itemAt(scrolledPosition));
        }
        QContextMenuEvent context(QContextMenuEvent::Mouse, scrolledPosition,
            tree->viewport()->mapToGlobal(scrolledPosition));
        QApplication::sendEvent(tree->viewport(), &context);
        QVERIFY2(checked, qPrintable(item ? item->text(0) : QStringLiteral("blank")));
        if (!item) {
            window.findChild<QLineEdit *>(QStringLiteral("modelFilter"))->clear();
            QApplication::processEvents();
        }
    };
    QTreeWidgetItem *lookupCategory = nullptr;
    for (int index = 0; index < tree->topLevelItemCount(); ++index) {
        if (tree->topLevelItem(index)->text(0).startsWith(QStringLiteral("Lookups")))
            lookupCategory = tree->topLevelItem(index);
    }
    QVERIFY(lookupCategory);
    checkMenu(lookupCategory, false, false, true);
    checkMenu(itemFor(stock), true, true);
    checkMenu(itemFor(lookup), true, true);
    checkMenu(itemFor(data), true, true);
    const QList<QTreeWidgetItem *> macroItems = tree->findItems(QStringLiteral("Menu Macro (0/1)"),
        Qt::MatchExactly | Qt::MatchRecursive, 0);
    QCOMPARE(macroItems.size(), 1);
    checkMenu(macroItems.front(), true, true);
    checkMenu(nullptr, false, false, true);

    bool formulaShown = false;
    QTimer::singleShot(0, &window, [&window]() {
        auto *menu = qobject_cast<QMenu *>(QApplication::activePopupWidget());
        if (QAction *edit = menu ? menu->findChild<QAction *>(QStringLiteral("editElementAction")) : nullptr)
            edit->trigger();
    });
    QTimer::singleShot(0, &window, [&formulaShown]() {
        auto *dialog = qobject_cast<ModelElementEditorDialog *>(QApplication::activeModalWidget());
        if (!dialog)
            return;
        formulaShown = true;
        dialog->reject();
    });
    const QPoint stockPosition = tree->visualItemRect(itemFor(stock)).center();
    QContextMenuEvent stockContext(QContextMenuEvent::Mouse, stockPosition,
        tree->viewport()->mapToGlobal(stockPosition));
    QApplication::sendEvent(tree->viewport(), &stockContext);
    QVERIFY(formulaShown);

    bool lookupShown = false;
    QTimer::singleShot(0, &window, [&window]() {
        auto *menu = qobject_cast<QMenu *>(QApplication::activePopupWidget());
        if (QAction *edit = menu ? menu->findChild<QAction *>(QStringLiteral("editElementAction")) : nullptr)
            edit->trigger();
    });
    QTimer::singleShot(0, &window, [&lookupShown]() {
        auto *dialog = qobject_cast<ModelElementEditorDialog *>(QApplication::activeModalWidget());
        if (!dialog)
            return;
        lookupShown = true;
        dialog->reject();
    });
    const QPoint lookupPosition = tree->visualItemRect(itemFor(lookup)).center();
    QContextMenuEvent lookupContext(QContextMenuEvent::Mouse, lookupPosition,
        tree->viewport()->mapToGlobal(lookupPosition));
    QApplication::sendEvent(tree->viewport(), &lookupContext);
    QVERIFY(lookupShown);

    QTimer::singleShot(0, &window, [lockAction]() {
        auto *menu = qobject_cast<QMenu *>(QApplication::activePopupWidget());
        if (menu && menu->actions().contains(lockAction))
            lockAction->trigger();
    });
    const QPoint blank(tree->viewport()->width() - 3, tree->viewport()->height() - 3);
    QContextMenuEvent lockContext(QContextMenuEvent::Mouse, blank, tree->viewport()->mapToGlobal(blank));
    QApplication::sendEvent(tree->viewport(), &lockContext);
    QVERIFY(scene->editingLocked());
    QVERIFY(lockAction->isChecked());
    QCOMPARE(lockAction->text(), QStringLiteral("Unlock model"));
}

void TestEditor::modelPanelVariableSelection()
{
    MainWindow window;
    window.resize(1000, 800);
    window.show();
    QVERIFY(QTest::qWaitForWindowExposed(&window));
    auto *controller = window.findChild<DocumentController *>();
    auto *simulation = window.findChild<SimulationController *>();
    const EntityId rate = controller->createVariable(ElementKind::Variable, QPointF());
    controller->renameElement(rate, "rate");
    controller->setEquation(rate, "2");
    const EntityId output = controller->createVariable(ElementKind::Variable, QPointF(200.0, 0.0));
    controller->renameElement(output, "output");
    controller->setEquation(output, "rate * 2");
    QVERIFY(simulation->start("selection"));
    QTRY_COMPARE(simulation->status(), SimulationSessionStatus::Completed);
    QTRY_VERIFY(!simulation->isBusy());

    auto *tree = window.findChild<QTreeWidget *>(QStringLiteral("modelTree"));
    auto *modelDock = window.findChild<QDockWidget *>(QStringLiteral("modelDock"));
    if (modelDock) {
        modelDock->show();
        modelDock->raise();
    }
    auto *workbench = window.findChild<QComboBox *>(QStringLiteral("workbenchVariableCombo"));
    auto *scene = window.findChild<DiagramScene *>();
    auto *panel = window.findChild<ModelPanel *>();
    QVERIFY(tree && workbench && scene && panel);
    QVERIFY(!window.findChild<QDockWidget *>(QStringLiteral("constantsDock")));
    int selectionEvents = 0;
    connect(panel, &ModelPanel::elementSelected, &window, [&selectionEvents](EntityId) { ++selectionEvents; });
    const auto click = [&](EntityId id) {
        const QString name = controller->document().find(id)->kind() == ElementKind::Variable
            ? static_cast<const ModelElement *>(controller->document().find(id))->displayName() : QString();
        const QList<QTreeWidgetItem *> matches = tree->findItems(name, Qt::MatchExactly | Qt::MatchRecursive, 0);
        QVERIFY(matches.size() == 1);
        tree->scrollToItem(matches.front());
        tree->setCurrentItem(matches.front());
        QApplication::processEvents();
    };
    simulation->setWorkbenchVariable(output);
    click(rate);
    QCOMPARE(selectionEvents, 1);
    QCOMPARE(simulation->workbenchNameKey(), QStringLiteral("output"));
    QVERIFY(scene->item(rate)->isSelected());
    click(output);
    QCOMPARE(simulation->workbenchNameKey(), QStringLiteral("output"));
    QCOMPARE(workbench->currentData().toString(), QStringLiteral("output"));
    QVERIFY(scene->item(output)->isSelected());

    auto *view = window.findChild<DiagramView *>();
    QVERIFY(view);
    QTest::mouseClick(view->viewport(), Qt::LeftButton, Qt::NoModifier,
        view->mapFromScene(scene->item(rate)->center()));
    QCOMPARE(simulation->workbenchNameKey(), QStringLiteral("output"));
    QVERIFY(scene->item(rate)->isSelected());
    QTest::mouseClick(view->viewport(), Qt::LeftButton, Qt::NoModifier,
        view->mapFromScene(scene->item(output)->center()));
    QCOMPARE(simulation->workbenchNameKey(), QStringLiteral("output"));
    QCOMPARE(workbench->currentData().toString(), QStringLiteral("output"));
}

void TestEditor::toolbarClickPreviewPlacement()
{
    MainWindow toolWindow;
    toolWindow.resize(1000, 700);
    toolWindow.show();
    QApplication::processEvents();
    QVERIFY(toolWindow.findChild<QDockWidget *>(QStringLiteral("paletteDock")) == nullptr);
    DiagramScene *toolScene = toolWindow.findChild<DiagramScene *>();
    QToolBar *editToolBar = toolWindow.findChild<QToolBar *>(QStringLiteral("editToolBar"));
    QVERIFY(toolScene && editToolBar);

    const DiagramScene::Tool toolbarTools[] = {
        DiagramScene::Tool::AddVariable, DiagramScene::Tool::AddStock,
        DiagramScene::Tool::AddFlow, DiagramScene::Tool::Connect, DiagramScene::Tool::AddComment};
    const char *toolbarNames[] = {"Variable", "Stock", "Flow", "Connector", "Comment"};
    for (int index = 0; index < 5; ++index) {
        QAction *action = editorToolAction(toolWindow, QString::fromLatin1(toolbarNames[index]));
        QVERIFY(action);
        QWidget *button = toolbarTools[index] == DiagramScene::Tool::Connect
            ? toolWindow.findChild<QToolButton *>(QStringLiteral("connectorToolButton"))
            : editToolBar->widgetForAction(action);
        QVERIFY(button);
        QVERIFY2(button->isVisible(), toolbarNames[index]);
        clickToolButtonAction(button);
        QVERIFY2(toolScene->tool() == toolbarTools[index], toolbarNames[index]);
    }
    QVERIFY(editorToolAction(toolWindow, QStringLiteral("Cloud")) == nullptr);

    QAction *selectAction = editorToolAction(toolWindow, QStringLiteral("Select"));
    QAction *flowAction = editorToolAction(toolWindow, QStringLiteral("Flow"));
    QAction *arrowAction = editorToolAction(toolWindow, QStringLiteral("Connector"));
    QVERIFY(selectAction && flowAction && arrowAction);
    QVERIFY(selectAction->isCheckable() && flowAction->isCheckable() && arrowAction->isCheckable());
    QVERIFY(selectAction->actionGroup() == flowAction->actionGroup());
    QVERIFY(selectAction->actionGroup() == arrowAction->actionGroup());
    QStringList actualToolOrder;
    for (QAction *action : editToolBar->actions()) {
        QAction *toolAction = action;
        QWidget *widget = editToolBar->widgetForAction(action);
        if (widget) {
            auto *button = qobject_cast<QToolButton *>(widget);
            if (button && button->defaultAction())
                toolAction = button->defaultAction();
        }
        if (toolAction && toolAction->actionGroup() == selectAction->actionGroup())
            actualToolOrder.push_back(toolAction->text());
    }
    QCOMPARE(actualToolOrder, QStringList({"Select", "Variable", "Stock", "Flow", "Connector", "Comment", "Loop Identifier", "Canvas Chart", "Parameter Panel"}));
    QAction *lockAction = toolWindow.findChild<QAction *>(QStringLiteral("lockAction"));
    QVERIFY(lockAction);
    QVERIFY(editToolBar->actions().indexOf(lockAction) >= 0);
    QVERIFY(editToolBar->actions().indexOf(lockAction) < editToolBar->actions().indexOf(selectAction));

    const ElementKind entityKinds[] = {
        ElementKind::Stock, ElementKind::Variable, ElementKind::Cloud, ElementKind::Comment};
    const DiagramScene::Tool entityTools[] = {
        DiagramScene::Tool::AddStock, DiagramScene::Tool::AddVariable,
        DiagramScene::Tool::AddCloud, DiagramScene::Tool::AddComment};
    const QString previewNames[] = {QStringLiteral("Stock"), QStringLiteral("Variable"), QString(), QString()};
    for (int index = 0; index < 4; ++index) {
        DocumentController controller;
        DiagramScene scene(&controller);
        DiagramView view(&scene);
        view.resize(640, 480);
        view.show();
        QApplication::processEvents();
        scene.setTool(entityTools[index]);
        DiagramItem *preview = creationPreviewItem(scene);
        QVERIFY(preview);
        QVERIFY(!preview->isVisible());
        QVERIFY(scene.item(0) == nullptr);
        if (!previewNames[index].isEmpty()) {
            auto *variablePreview = dynamic_cast<VariableItem *>(preview);
            QCOMPARE(variablePreview->name(), previewNames[index]);
            QCOMPARE(QFontMetricsF(variablePreview->labelFont()).elidedText(variablePreview->name(),
                Qt::ElideRight, variablePreview->labelRect().width()), previewNames[index]);
        }

        const QPoint point(120 + index * 20, 140 + index * 20);
        QMouseEvent move(QEvent::MouseMove, point, view.viewport()->mapToGlobal(point),
            Qt::NoButton, Qt::NoButton, Qt::NoModifier);
        QApplication::sendEvent(view.viewport(), &move);
        QVERIFY(preview->isVisible());
        QCOMPARE(preview->opacity(), 0.45);
        QVERIFY(!(preview->flags() & QGraphicsItem::ItemIsMovable));
        QVERIFY(!(preview->flags() & QGraphicsItem::ItemIsSelectable));
        QCOMPARE(preview->acceptedMouseButtons(), Qt::NoButton);
        const QPointF expected = scene.snapPoint(view.mapToScene(point));
        QVERIFY(QLineF(preview->pos(), expected).length() < 1e-9);
        QVERIFY(controller.document().elements().empty());
        QCOMPARE(controller.undoStack().count(), 0);

        const QImage renderedPreview = scene.renderImage();
        QVERIFY(preview->isVisible());
        scene.hideCreationPreview();
        const QImage hiddenPreview = scene.renderImage();
        QCOMPARE(renderedPreview, hiddenPreview);

        QEvent leave(QEvent::Leave);
        QApplication::sendEvent(&view, &leave);
        QVERIFY(!preview->isVisible());
        QApplication::sendEvent(view.viewport(), &move);
        QVERIFY(preview->isVisible());

        QMouseEvent press(QEvent::MouseButtonPress, point, view.viewport()->mapToGlobal(point),
            Qt::LeftButton, Qt::LeftButton, Qt::NoModifier);
        QApplication::sendEvent(view.viewport(), &press);
        QMouseEvent release(QEvent::MouseButtonRelease, point, view.viewport()->mapToGlobal(point),
            Qt::LeftButton, Qt::NoButton, Qt::NoModifier);
        QApplication::sendEvent(view.viewport(), &release);
        QCOMPARE(scene.tool(), entityTools[index]);
        QVERIFY(creationPreviewItem(scene) == nullptr);
        QCOMPARE(controller.undoStack().count(), 1);
        const QVector<EntityId> selected = scene.selectedElementIds();
        QVERIFY(selected.size() == 1);
        const DocumentElement *element = controller.document().find(selected.front());
        QVERIFY(element);
        QCOMPARE(element->kind(), entityKinds[index]);
        QVERIFY(QLineF(scene.item(selected.front())->pos(), expected).length() < 1e-9);
        const QPoint secondPoint = point + QPoint(60, 60);
        QMouseEvent secondPress(QEvent::MouseButtonPress, secondPoint, view.viewport()->mapToGlobal(secondPoint),
            Qt::LeftButton, Qt::LeftButton, Qt::NoModifier);
        QApplication::sendEvent(view.viewport(), &secondPress);
        QMouseEvent secondRelease(QEvent::MouseButtonRelease, secondPoint, view.viewport()->mapToGlobal(secondPoint),
            Qt::LeftButton, Qt::NoButton, Qt::NoModifier);
        QApplication::sendEvent(view.viewport(), &secondRelease);
        QCOMPARE(scene.tool(), entityTools[index]);
        QCOMPARE(controller.undoStack().count(), 2);
        const QVector<EntityId> secondSelection = scene.selectedElementIds();
        QVERIFY(secondSelection.size() == 1);
        QVERIFY(secondSelection.front() != selected.front());
        const DocumentElement *secondElement = controller.document().find(secondSelection.front());
        QVERIFY(secondElement);
        QCOMPARE(secondElement->kind(), entityKinds[index]);
        if (entityKinds[index] == ElementKind::Stock || entityKinds[index] == ElementKind::Variable) {
            const auto *secondVariable = static_cast<const ModelElement *>(secondElement);
            QCOMPARE(secondVariable->displayName(), QStringLiteral("%1%2").arg(previewNames[index]).arg(2));
        }
        controller.undoStack().undo();
        controller.undoStack().undo();
        QVERIFY(controller.document().elements().empty());
        controller.undoStack().redo();
        QVERIFY(controller.document().find(selected.front()));
    }

    DocumentController *toolController = toolWindow.findChild<DocumentController *>();
    DiagramView *toolView = toolWindow.findChild<DiagramView *>();
    QVERIFY(toolController && toolView);
    const auto rightClickCanvas = [toolView]() {
        const QPoint point = toolView->viewport()->rect().center();
        QMouseEvent press(QEvent::MouseButtonPress, point, toolView->viewport()->mapToGlobal(point),
            Qt::RightButton, Qt::RightButton, Qt::NoModifier);
        QApplication::sendEvent(toolView->viewport(), &press);
        QMouseEvent release(QEvent::MouseButtonRelease, point, toolView->viewport()->mapToGlobal(point),
            Qt::RightButton, Qt::NoButton, Qt::NoModifier);
        QApplication::sendEvent(toolView->viewport(), &release);
    };
    EntityId routeNodes[3];
    for (int index = 0; index < 3; ++index)
        routeNodes[index] = toolController->createVariable(ElementKind::Stock, QPointF(index * 240.0, 0.0));
    toolView->centerOn(QPointF(240.0, 0.0));

    QTest::mouseClick(editToolBar->widgetForAction(flowAction), Qt::LeftButton, Qt::NoModifier,
        editToolBar->widgetForAction(flowAction)->rect().center());
    QCOMPARE(toolScene->tool(), DiagramScene::Tool::AddFlow);
    for (int index = 0; index < 2; ++index) {
        clickConnection(*toolView, toolScene->item(routeNodes[index])->center(), toolScene->item(routeNodes[index + 1])->center());
        QCOMPARE(toolScene->tool(), DiagramScene::Tool::AddFlow);
        QVERIFY(flowAction->isChecked());
    }
    const ModelElement *firstFlow = toolController->document().findByName("Flow1");
    const ModelElement *secondFlow = toolController->document().findByName("Flow2");
    QVERIFY(firstFlow && secondFlow);
    QCOMPARE(static_cast<const Flow *>(firstFlow)->endpoints().from, routeNodes[0]);
    QCOMPARE(static_cast<const Flow *>(firstFlow)->endpoints().to, routeNodes[1]);
    QCOMPARE(static_cast<const Flow *>(secondFlow)->endpoints().from, routeNodes[1]);
    QCOMPARE(static_cast<const Flow *>(secondFlow)->endpoints().to, routeNodes[2]);
    rightClickCanvas();
    QCOMPARE(toolScene->tool(), DiagramScene::Tool::Select);
    QVERIFY(selectAction->isChecked());
    QVERIFY(!flowAction->isChecked());

    auto *connectorButton = toolWindow.findChild<QToolButton *>(QStringLiteral("connectorToolButton"));
    QVERIFY(connectorButton);
    clickToolButtonAction(connectorButton);
    QCOMPARE(toolScene->tool(), DiagramScene::Tool::Connect);
    for (int index = 0; index < 2; ++index) {
        clickConnection(*toolView, toolScene->item(routeNodes[index])->center(), toolScene->item(routeNodes[index + 1])->center());
        QCOMPARE(toolScene->tool(), DiagramScene::Tool::Connect);
        QVERIFY(arrowAction->isChecked());
    }
    int connectorCount = 0;
    for (const DocumentElement &element : toolController->document().elements()) {
        if (element.kind() == ElementKind::Connector)
            ++connectorCount;
    }
    QCOMPARE(connectorCount, 2);

    rightClickCanvas();
    QCOMPARE(toolScene->tool(), DiagramScene::Tool::Select);
    QVERIFY(selectAction->isChecked());
    QVERIFY(!flowAction->isChecked());
    QVERIFY(!arrowAction->isChecked());

    QAction *commentAction = editorToolAction(toolWindow, QStringLiteral("Comment"));
    QVERIFY(commentAction);
    clickToolButtonAction(editToolBar->widgetForAction(commentAction));
    QCOMPARE(toolScene->tool(), DiagramScene::Tool::AddComment);
    const QPoint commentPoints[] = {
        toolView->mapFromScene(QPointF(200.0, 180.0)),
        toolView->mapFromScene(QPointF(320.0, 240.0))};
    for (const QPoint &point : commentPoints) {
        QTest::mouseClick(toolView->viewport(), Qt::LeftButton, Qt::NoModifier, point);
        QCOMPARE(toolScene->tool(), DiagramScene::Tool::AddComment);
        QVERIFY(commentAction->isChecked());
        QVERIFY(!selectAction->isChecked());
    }
    int commentCount = 0;
    for (const DocumentElement &element : toolController->document().elements()) {
        if (element.kind() == ElementKind::Comment)
            ++commentCount;
    }
    QCOMPARE(commentCount, 2);
    rightClickCanvas();
    QCOMPARE(toolScene->tool(), DiagramScene::Tool::Select);
    QVERIFY(selectAction->isChecked());
    QVERIFY(!commentAction->isChecked());

    const DiagramScene::Tool placementTools[] = {
        DiagramScene::Tool::AddStock, DiagramScene::Tool::AddVariable, DiagramScene::Tool::AddCloud,
        DiagramScene::Tool::AddComment, DiagramScene::Tool::AddLoop, DiagramScene::Tool::AddChart,
        DiagramScene::Tool::AddSliderGroup};
    const auto beforePlacementCancel = std::distance(toolController->document().elements().begin(),
        toolController->document().elements().end());
    for (const DiagramScene::Tool tool : placementTools) {
        toolScene->setTool(tool);
        rightClickCanvas();
        QCOMPARE(toolScene->tool(), DiagramScene::Tool::Select);
        QVERIFY(selectAction->isChecked());
        QVERIFY(creationPreviewItem(*toolScene) == nullptr);
    }
    QCOMPARE(std::distance(toolController->document().elements().begin(),
        toolController->document().elements().end()), beforePlacementCancel);

    DocumentController controller;
    DiagramScene scene(&controller);
    QGraphicsSceneMouseEvent move(QEvent::GraphicsSceneMouseMove);
    move.setButtons(Qt::NoButton);
    move.setScenePos(QPointF(100.0, 100.0));
    scene.setTool(DiagramScene::Tool::AddComment);
    QApplication::sendEvent(&scene, &move);
    QVERIFY(creationPreviewItem(scene));
    QKeyEvent escape(QEvent::KeyPress, Qt::Key_Escape, Qt::NoModifier);
    QApplication::sendEvent(&scene, &escape);
    QCOMPARE(scene.tool(), DiagramScene::Tool::Select);
    QVERIFY(creationPreviewItem(scene) == nullptr);
    QVERIFY(controller.document().elements().empty());

    scene.setTool(DiagramScene::Tool::AddStock);
    QApplication::sendEvent(&scene, &move);
    QVERIFY(creationPreviewItem(scene));
    QGraphicsSceneMouseEvent rightClick(QEvent::GraphicsSceneMousePress);
    rightClick.setButton(Qt::RightButton);
    rightClick.setButtons(Qt::RightButton);
    rightClick.setScenePos(QPointF(100.0, 100.0));
    QApplication::sendEvent(&scene, &rightClick);
    QCOMPARE(scene.tool(), DiagramScene::Tool::Select);
    QVERIFY(creationPreviewItem(scene) == nullptr);
    QVERIFY(controller.document().elements().empty());

    scene.setTool(DiagramScene::Tool::AddVariable);
    QApplication::sendEvent(&scene, &move);
    QVERIFY(creationPreviewItem(scene));
    controller.replaceDocument(Document {});
    QVERIFY(creationPreviewItem(scene) == nullptr);

    DocumentController boundsController;
    DiagramScene boundsScene(&boundsController);
    const EntityId boundsStock = boundsController.createVariable(ElementKind::Stock, QPointF());
    DiagramView boundsView(&boundsScene);
    boundsView.resize(640, 480);
    boundsScene.setTool(DiagramScene::Tool::AddComment);
    QGraphicsSceneMouseEvent farMove(QEvent::GraphicsSceneMouseMove);
    farMove.setButtons(Qt::NoButton);
    farMove.setScenePos(QPointF(10000.0, 10000.0));
    QApplication::sendEvent(&boundsScene, &farMove);
    const DiagramItem *farPreview = creationPreviewItem(boundsScene);
    QVERIFY(farPreview && farPreview->isVisible());
    boundsController.setEquation(boundsStock, QStringLiteral("1"));
    QVERIFY(!boundsScene.sceneRect().contains(farPreview->pos()));
    boundsView.fitAll();
    const QTransform previewFit = boundsView.transform();
    boundsScene.setTool(DiagramScene::Tool::Select);
    boundsView.fitAll();
    QCOMPARE(previewFit, boundsView.transform());

    auto *ownedScene = new DiagramScene(&controller);
    ownedScene->setTool(DiagramScene::Tool::AddCloud);
    QVERIFY(creationPreviewItem(*ownedScene));
    delete ownedScene;
}

void TestEditor::rubberConnectionAndSelection()
{
    DocumentController controller;
    DiagramScene scene(&controller);
    const EntityId source = controller.createVariable(ElementKind::Stock, QPointF(0.0, 0.0));
    const EntityId target = controller.createVariable(ElementKind::Variable, QPointF(240.0, 0.0));

    QGraphicsSceneMouseEvent press(QEvent::GraphicsSceneMousePress);
    press.setButton(Qt::LeftButton);
    press.setButtons(Qt::LeftButton);
    press.setScenePos(QPointF(0.0, 0.0));
    QApplication::sendEvent(&scene, &press);
    QGraphicsSceneMouseEvent release(QEvent::GraphicsSceneMouseRelease);
    release.setButton(Qt::LeftButton);
    release.setButtons(Qt::NoButton);
    release.setScenePos(QPointF(0.0, 0.0));
    QApplication::sendEvent(&scene, &release);
    QVERIFY(scene.item(source)->isSelected());

    scene.setTool(DiagramScene::Tool::Connect);
    QApplication::sendEvent(&scene, &press);
    QGraphicsSceneMouseEvent move(QEvent::GraphicsSceneMouseMove);
    move.setButtons(Qt::NoButton);
    move.setScenePos(QPointF(120.0, 0.0));
    QApplication::sendEvent(&scene, &move);
    release.setScenePos(QPointF(240.0, 0.0));
    press.setScenePos(release.scenePos());
    QApplication::sendEvent(&scene, &press);
    QApplication::sendEvent(&scene, &release);
    const auto &document = controller.document();
    QVERIFY(document.find(3));
    QCOMPARE(document.find(3)->kind(), ElementKind::Connector);
    QCOMPARE(scene.tool(), DiagramScene::Tool::Connect);

    const auto beforeCancelledArrow = std::distance(document.elements().begin(), document.elements().end());
    press.setScenePos(QPointF());
    QApplication::sendEvent(&scene, &press);
    move.setScenePos(QPointF(120.0, 0.0));
    QApplication::sendEvent(&scene, &move);
    QGraphicsSceneMouseEvent cancelArrow(QEvent::GraphicsSceneMousePress);
    cancelArrow.setButton(Qt::RightButton);
    cancelArrow.setButtons(Qt::RightButton);
    cancelArrow.setScenePos(QPointF(120.0, 0.0));
    QApplication::sendEvent(&scene, &cancelArrow);
    QCOMPARE(scene.tool(), DiagramScene::Tool::Select);
    QCOMPARE(std::distance(document.elements().begin(), document.elements().end()), beforeCancelledArrow);

    const EntityId cloud = controller.createCloud(QPointF(480.0, 0.0));
    scene.setTool(DiagramScene::Tool::AddFlow);
    press.setScenePos(QPointF());
    QApplication::sendEvent(&scene, &press);
    release.setScenePos(QPointF(480.0, 0.0));
    press.setScenePos(release.scenePos());
    QApplication::sendEvent(&scene, &press);
    QApplication::sendEvent(&scene, &release);
    const EntityId flow = controller.document().findByName("Flow1")->id();
    QCOMPARE(document.find(flow)->kind(), ElementKind::Flow);
    QCOMPARE(static_cast<const Flow *>(document.find(flow))->endpoints().from, source);
    QCOMPARE(static_cast<const Flow *>(document.find(flow))->endpoints().to, cloud);

    scene.setTool(DiagramScene::Tool::AddFlow);
    press.setScenePos(QPointF(600.0, 100.0));
    QApplication::sendEvent(&scene, &press);
    move.setScenePos(QPointF(700.0, 100.0));
    QApplication::sendEvent(&scene, &move);
    release.setScenePos(QPointF(800.0, 100.0));
    press.setScenePos(release.scenePos());
    QApplication::sendEvent(&scene, &press);
    QApplication::sendEvent(&scene, &release);
    const EntityId blankFlow = document.findByName("Flow2")->id();
    const FlowEndpoints blankEndpoints = static_cast<const Flow *>(document.find(blankFlow))->endpoints();
    QCOMPARE(document.find(blankEndpoints.from)->kind(), ElementKind::Cloud);
    QCOMPARE(document.find(blankEndpoints.to)->kind(), ElementKind::Cloud);
    QCOMPARE(document.view(kDefaultViewId).position(blankEndpoints.from), Vec2({600.0, 100.0}));
    QCOMPARE(document.view(kDefaultViewId).position(blankEndpoints.to), Vec2({800.0, 100.0}));
    controller.undoStack().undo();
    QVERIFY(!document.find(blankFlow) && !document.find(blankEndpoints.from) && !document.find(blankEndpoints.to));
    QVERIFY(!scene.item(blankFlow) && !scene.item(blankEndpoints.from) && !scene.item(blankEndpoints.to));
    controller.undoStack().redo();
    QVERIFY(scene.item(blankFlow) && scene.item(blankEndpoints.from) && scene.item(blankEndpoints.to));
    QCOMPARE(static_cast<const Flow *>(document.find(blankFlow))->endpoints(), blankEndpoints);

    const auto beforeArrow = std::distance(document.elements().begin(), document.elements().end());
    scene.setTool(DiagramScene::Tool::Connect);
    press.setScenePos(QPointF(1000.0, 300.0));
    QApplication::sendEvent(&scene, &press);
    release.setScenePos(QPointF(1100.0, 300.0));
    press.setScenePos(release.scenePos());
    QApplication::sendEvent(&scene, &press);
    QApplication::sendEvent(&scene, &release);
    QCOMPARE(std::distance(document.elements().begin(), document.elements().end()), beforeArrow);
}

void TestEditor::connectToolTargetsFlow()
{
    DocumentController controller;
    DiagramScene scene(&controller);
    const EntityId source = controller.createVariable(ElementKind::Variable, QPointF(0.0, -200.0));
    const EntityId stock = controller.createVariable(ElementKind::Stock, QPointF(0.0, 0.0));
    const EntityId cloud = controller.createCloud(QPointF(400.0, 0.0));
    const EntityId flow = controller.createFlow(stock, cloud);
    auto *flowItem = dynamic_cast<FlowItem *>(scene.item(flow));
    QVERIFY(flowItem);

    DiagramView view(&scene);
    view.resize(800, 600);
    view.centerOn(QPointF(100.0, 0.0));
    view.show();
    QVERIFY(QTest::qWaitForWindowExposed(&view));
    scene.setTool(DiagramScene::Tool::Connect);

    const QPoint start = view.mapFromScene(scene.item(source)->center());
    const QPoint end = view.mapFromScene(flowItem->center());
    QMouseEvent press(QEvent::MouseButtonPress, start, view.viewport()->mapToGlobal(start), Qt::LeftButton, Qt::LeftButton, Qt::NoModifier);
    QApplication::sendEvent(view.viewport(), &press);
    QMouseEvent move(QEvent::MouseMove, end, view.viewport()->mapToGlobal(end), Qt::NoButton, Qt::LeftButton, Qt::NoModifier);
    QApplication::sendEvent(view.viewport(), &move);
    QVERIFY(flowItem->isEndpointTargetHighlighted());
    QVERIFY(!flowItem->isSelected());
    QTest::qWait(20);
    const QImage highlighted = view.grab().toImage();
    QVERIFY(itemColorCount(highlighted, view, flowItem, diagram_palette::EndpointTargetColor) > 0);
    QMouseEvent endPress(QEvent::MouseButtonPress, end, view.viewport()->mapToGlobal(end), Qt::LeftButton, Qt::LeftButton, Qt::NoModifier);
    QApplication::sendEvent(view.viewport(), &endPress);
    QMouseEvent release(QEvent::MouseButtonRelease, end, view.viewport()->mapToGlobal(end), Qt::LeftButton, Qt::NoButton, Qt::NoModifier);
    QApplication::sendEvent(view.viewport(), &release);
    QVERIFY(!flowItem->isEndpointTargetHighlighted());

    const QVector<EntityId> selection = scene.selectedElementIds();
    QCOMPARE(selection.size(), std::size_t(1));
    const EntityId connector = selection.front();
    const auto *created = dynamic_cast<const Connector *>(controller.document().find(connector));
    QVERIFY(created);
    QCOMPARE(created->from(), source);
    QCOMPARE(created->to(), flow);
    const auto *arrow = dynamic_cast<ArrowItem *>(scene.item(connector));
    QVERIFY(arrow);
    QCOMPARE(arrow->from(), scene.item(source));
    QCOMPARE(arrow->to(), flowItem);

    controller.undoStack().undo();
    QVERIFY(!controller.document().find(connector));
    QVERIFY(!scene.item(connector));
    controller.undoStack().redo();
    created = dynamic_cast<const Connector *>(controller.document().find(connector));
    QVERIFY(created);
    QCOMPARE(created->from(), source);
    QCOMPARE(created->to(), flow);

    QTemporaryDir directory;
    QVERIFY(directory.isValid());
    QString error;
    const QString nativePath = directory.filePath(QStringLiteral("connector-to-flow.qds"));
    QVERIFY2(qds::io::DocumentFile::save(nativePath, controller.document(), qds::io::Workspace {}, &error), qPrintable(error));
    Document nativeLoaded;
    qds::io::Workspace workspace;
    QVERIFY2(qds::io::DocumentFile::open(nativePath, nativeLoaded, workspace, &error), qPrintable(error));
    const Connector *nativeConnector = nullptr;
    for (const DocumentElement &element : nativeLoaded.elements()) {
        if (element.kind() == ElementKind::Connector)
            nativeConnector = static_cast<const Connector *>(&element);
    }
    QVERIFY(nativeConnector);
    const ModelElement *nativeSource = nativeLoaded.findByName("Variable1");
    const ModelElement *nativeFlow = nativeLoaded.findByName("Flow1");
    QVERIFY(nativeSource && nativeFlow);
    QCOMPARE(nativeConnector->from(), nativeSource->id());
    QCOMPARE(nativeConnector->to(), nativeFlow->id());

    const QString xmilePath = directory.filePath(QStringLiteral("connector-to-flow.xmile"));
    QVERIFY2(qds::io::XmileFile::exportFile(xmilePath, controller.document(), kDefaultViewId, &error), qPrintable(error));
    Document xmileLoaded;
    QVERIFY2(qds::io::XmileFile::importFile(xmilePath, xmileLoaded, &error), qPrintable(error));
    const ModelElement *xmileSource = xmileLoaded.findByName("Variable1");
    const ModelElement *xmileFlow = xmileLoaded.findByName("Flow1");
    QVERIFY(xmileSource && xmileFlow);
    int matchingConnectors = 0;
    for (const DocumentElement &element : xmileLoaded.elements()) {
        if (element.kind() != ElementKind::Connector)
            continue;
        const auto &candidate = static_cast<const Connector &>(element);
        if (candidate.from() == xmileSource->id() && candidate.to() == xmileFlow->id())
            ++matchingConnectors;
    }
    QCOMPARE(matchingConnectors, 1);

    const EntityId arrowTarget = controller.createVariable(ElementKind::Variable, QPointF(400.0, -200.0));
    const EntityId existingArrow = controller.createConnector(source, arrowTarget);
    QVERIFY(existingArrow != 0);
    const QPointF arrowMiddle = dynamic_cast<ArrowItem *>(scene.item(existingArrow))->geometryPath().pointAtPercent(0.5);
    const auto beforeInvalidTarget = std::distance(controller.document().elements().begin(), controller.document().elements().end());
    const QPoint invalidStart = view.mapFromScene(scene.item(stock)->center());
    const QPoint invalidEnd = view.mapFromScene(arrowMiddle);
    QMouseEvent invalidPress(QEvent::MouseButtonPress, invalidStart, view.viewport()->mapToGlobal(invalidStart), Qt::LeftButton, Qt::LeftButton, Qt::NoModifier);
    QApplication::sendEvent(view.viewport(), &invalidPress);
    QMouseEvent invalidMove(QEvent::MouseMove, invalidEnd, view.viewport()->mapToGlobal(invalidEnd), Qt::NoButton, Qt::LeftButton, Qt::NoModifier);
    QApplication::sendEvent(view.viewport(), &invalidMove);
    QMouseEvent invalidRelease(QEvent::MouseButtonRelease, invalidEnd, view.viewport()->mapToGlobal(invalidEnd), Qt::LeftButton, Qt::NoButton, Qt::NoModifier);
    QApplication::sendEvent(view.viewport(), &invalidRelease);
    QCOMPARE(std::distance(controller.document().elements().begin(), controller.document().elements().end()), beforeInvalidTarget);
}

void TestEditor::connectionContextMenu()
{
    DocumentController controller;
    DiagramScene scene(&controller);
    const EntityId stock = controller.createVariable(ElementKind::Stock, QPointF(0.0, 0.0));
    const EntityId auxiliary = controller.createVariable(ElementKind::Variable, QPointF(240.0, 0.0));
    const EntityId id = controller.createConnector(stock, auxiliary);

    struct State {
        bool executed = false;
        bool valid = false;
    };
    auto state = std::make_shared<State>();
    QTimer::singleShot(0, &scene, [state]() {
        state->executed = true;
        QMenu *menu = qobject_cast<QMenu *>(QApplication::activePopupWidget());
        if (!menu)
            return;
        const QList<QMenu *> menus = menu->findChildren<QMenu *>();
        QMenu *routeMenu = nullptr;
        for (QMenu *child : menus) {
            if (child->title() == QStringLiteral("Route type"))
                routeMenu = child;
        }
        if (!routeMenu)
            return;
        const QList<QAction *> actions = routeMenu->actions();
        state->valid = actions.size() == 5;
        QActionGroup *group = routeMenu->actions().front()->actionGroup();
        state->valid = state->valid && group && group->isExclusive();
        QAction *straightAction = nullptr;
        QAction *resetAction = nullptr;
        QAction *lockAction = nullptr;
        for (QAction *action : menu->actions()) {
            state->valid = state->valid && action->text() != QStringLiteral("Reset automatic route")
                && action->text() != QStringLiteral("Lock route");
        }
        for (QAction *action : routeMenu->actions()) {
            if (action->text() == QStringLiteral("Reset automatic route"))
                resetAction = action;
            if (action->text() == QStringLiteral("Lock route"))
                lockAction = action;
        }
        state->valid = state->valid && resetAction && lockAction;
        for (QAction *action : actions) {
            if (action == resetAction)
                continue;
            state->valid = state->valid && action->isCheckable() && !action->icon().isNull();
            if (action->text() == QStringLiteral("Bezier"))
                state->valid = state->valid && action->isChecked();
            if (action->text() == QStringLiteral("Straight"))
                straightAction = action;
        }
        straightAction->trigger();
        menu->close();
    });

    QGraphicsSceneContextMenuEvent event(QEvent::GraphicsSceneContextMenu);
    event.setReason(QGraphicsSceneContextMenuEvent::Mouse);
    event.setScenePos(dynamic_cast<ArrowItem *>(scene.item(id))->geometryPath().pointAtPercent(0.5));
    event.setScreenPos(QPoint(100, 100));
    QApplication::sendEvent(&scene, &event);
    QVERIFY(state->executed);
    QVERIFY(state->valid);
    QCOMPARE(controller.document().view(kDefaultViewId).route(id).mode, RouteMode::Straight);
}

void TestEditor::orthogonalArrowDirections()
{
    auto arrowFor = [](const QPointF &sourcePosition) {
        DocumentController controller;
        DiagramScene scene(&controller);
        const EntityId source = controller.createVariable(ElementKind::Variable, sourcePosition);
        const EntityId target = controller.createVariable(ElementKind::Stock, QPointF());
        const EntityId id = controller.createConnector(source, target);
        Route route;
        route.mode = RouteMode::Orthogonal;
        route.manual = true;
        controller.setRoute(id, route);
        return dynamic_cast<ArrowItem *>(scene.item(id))->arrowHead();
    };
    const QPolygonF left = arrowFor(QPointF(-200.0, 0.0));
    const QPolygonF right = arrowFor(QPointF(200.0, 0.0));
    const QPolygonF above = arrowFor(QPointF(0.0, -200.0));
    const QPolygonF below = arrowFor(QPointF(0.0, 200.0));
    QVERIFY(!left.isEmpty() && !right.isEmpty() && !above.isEmpty() && !below.isEmpty());
    const auto direction = [](const QPolygonF &arrow) {
        return arrow[0] - (arrow[1] + arrow[2]) / 2.0;
    };
    QVERIFY(direction(left).x() > 0.0);
    QVERIFY(direction(right).x() < 0.0);
    QVERIFY(direction(above).y() > 0.0);
    QVERIFY(direction(below).y() < 0.0);
    QCOMPARE(left[0], QPointF(-60.0, 0.0));
    QCOMPARE(right[0], QPointF(60.0, 0.0));
    QCOMPARE(above[0], QPointF(0.0, -25.0));
    QCOMPARE(below[0], QPointF(0.0, 25.0));
    const QPolygonF diagonal = arrowFor(QPointF(200.0, 200.0));
    const bool horizontal = std::abs(direction(diagonal).y()) == 0.0
        && std::abs(direction(diagonal).x()) > 0.0;
    const bool vertical = std::abs(direction(diagonal).x()) == 0.0
        && std::abs(direction(diagonal).y()) > 0.0;
    QVERIFY(horizontal || vertical);
}

void TestEditor::actionIcons()
{
    MainWindow window;
    for (QAction *action : window.menuBar()->actions()) {
        QVERIFY(!action->text().isEmpty());
        QVERIFY(action->icon().isNull());
    }
    QVERIFY(window.findChild<ModelPanel *>());
    QVERIFY(window.findChild<QDockWidget *>(QStringLiteral("modelDock")));
    QVERIFY(window.findChild<QDockWidget *>(QStringLiteral("propertyDock")) == nullptr);
    QVERIFY(window.findChild<QDockWidget *>(QStringLiteral("navigationDock")) == nullptr);
    const QList<QToolBar *> toolBars = window.findChildren<QToolBar *>();
    QCOMPARE(toolBars.size(), 4);
    for (QToolBar *toolBar : toolBars) {
        for (QAction *action : toolBar->actions()) {
            if (!action->isSeparator() && !action->text().isEmpty())
                QVERIFY2(!action->icon().isNull(), qPrintable(action->text()));
        }
    }
    QVERIFY(window.findChild<QDockWidget *>(QStringLiteral("paletteDock")) == nullptr);
}

void TestEditor::unifiedIdUndoRedo()
{
    DocumentController controller;
    DiagramScene scene(&controller);
    const EntityId stock = controller.createVariable(ElementKind::Stock, QPointF());
    const EntityId cloud = controller.createCloud(QPointF(200.0, 0.0));
    const EntityId auxiliary = controller.createVariable(ElementKind::Variable, QPointF(100.0, 100.0));
    const EntityId flow = controller.createFlow(stock, cloud);
    const EntityId connector = controller.createConnector(auxiliary, flow);
    QCOMPARE(QVector<EntityId>({stock, cloud, auxiliary, flow, connector}), QVector<EntityId>({1, 2, 3, 4, 5}));
    controller.removeElements({stock});
    QVERIFY(!scene.item(flow) && !scene.item(connector));
    controller.undoStack().undo();
    QVERIFY(scene.item(stock) && scene.item(flow) && scene.item(connector));
    QCOMPARE(static_cast<const Flow *>(controller.document().find(flow))->endpoints().from, stock);
    QCOMPARE(static_cast<const Connector *>(controller.document().find(connector))->to(), flow);
    controller.undoStack().redo();
    QVERIFY(!scene.item(flow) && !scene.item(connector));
    controller.undoStack().undo();
    const EntityId next = controller.createVariable(ElementKind::Stock, QPointF(400.0, 0.0));
    QVERIFY(next > connector);
}

void TestEditor::lookupClipboardUndo()
{
    DocumentController controller;
    DiagramScene scene(&controller);
    const EntityId id = controller.createLookup(QPointF());
    QVERIFY(id != 0);
    const auto definition = LookupDefinition::create(
        {0.0, 1.0, 2.0}, {0.0, 2.0, 4.0}, LookupKind::Extrapolate);
    QVERIFY(definition && controller.setLookup(id, definition));
    QVERIFY(controller.document().find(id)->kind() == ElementKind::Lookup);
    const auto *model = dynamic_cast<const ModelElement *>(controller.document().find(id));
    QVERIFY(model && model->lookup() && *model->lookup() == *definition);

    controller.undoStack().undo();
    model = dynamic_cast<const ModelElement *>(controller.document().find(id));
    QVERIFY(model && model->lookup());
    QCOMPARE(model->lookup()->x(), (QVector<double> {0.0, 1.0}));
    controller.undoStack().redo();
    model = dynamic_cast<const ModelElement *>(controller.document().find(id));
    QVERIFY(model && model->lookup() && *model->lookup() == *definition);

    const ClipboardData copied = controller.copyElements({id});
    const QVector<EntityId> pasted = controller.pasteClipboard(copied, QPointF(100.0, 100.0));
    QCOMPARE(pasted.size(), std::size_t(1));
    model = dynamic_cast<const ModelElement *>(controller.document().find(pasted.front()));
    QVERIFY(model && model->lookup() && *model->lookup() == *definition);

    controller.removeElements({id});
    QVERIFY(!controller.document().find(id));
    controller.undoStack().undo();
    model = dynamic_cast<const ModelElement *>(controller.document().find(id));
    QVERIFY(model && model->lookup() && *model->lookup() == *definition);
}

void TestEditor::lookupAlternativesEditorAndClipboard()
{
    DocumentController controller;
    const EntityId id = controller.createLookup(QPointF());
    const auto base = LookupDefinition::create({0.0, 1.0}, {0.0, 1.0}, LookupKind::Continuous);
    const auto high = LookupDefinition::create({0.0, 1.0}, {2.0, 4.0}, LookupKind::Continuous);
    QVERIFY(base && high);
    const auto original = LookupAlternatives::create({
        LookupAlternative(QStringLiteral("base"), QStringLiteral("Base"), *base),
        LookupAlternative(QStringLiteral("high"), QStringLiteral("High"), *high)}, QStringLiteral("high"));
    QVERIFY(original);
    QVERIFY(controller.setLookupAlternatives(id, *original));

    ModelElementEditorDialog dialog(&controller, id);
    auto *points = dialog.findChild<QTableWidget *>(QStringLiteral("lookupPoints"));
    QVERIFY(points);
    QCOMPARE(points->item(1, 1)->text(), QStringLiteral("4"));
    points->item(1, 1)->setText(QStringLiteral("8"));
    dialog.accept();
    QCOMPARE(dialog.result(), QDialog::Accepted);
    const auto *lookup = dynamic_cast<const Lookup *>(controller.document().find(id));
    QVERIFY(lookup);
    QCOMPARE(lookup->alternatives().choices().size(), 2);
    QCOMPARE(lookup->alternatives().choices()[0].definition(), *base);
    QCOMPARE(lookup->alternatives().defaultChoiceKey(), QStringLiteral("high"));
    QCOMPARE(lookup->alternatives().defaultAlternative()->definition().y(), (QVector<double> {2.0, 8.0}));
    const LookupAlternatives edited = lookup->alternatives();

    controller.undoStack().undo();
    lookup = dynamic_cast<const Lookup *>(controller.document().find(id));
    QVERIFY(lookup && lookup->alternatives() == *original);
    controller.undoStack().redo();
    lookup = dynamic_cast<const Lookup *>(controller.document().find(id));
    QVERIFY(lookup && lookup->alternatives() == edited);

    const ClipboardData copied = controller.copyElements({id});
    const QVector<EntityId> pasted = controller.pasteClipboard(copied, QPointF(100.0, 100.0));
    QCOMPARE(pasted.size(), 1);
    lookup = dynamic_cast<const Lookup *>(controller.document().find(pasted.front()));
    QVERIFY(lookup && lookup->alternatives() == edited);
    controller.removeElements({id});
    controller.undoStack().undo();
    lookup = dynamic_cast<const Lookup *>(controller.document().find(id));
    QVERIFY(lookup && lookup->alternatives() == edited);
}

void TestEditor::lookupAlternativesDraftEditor()
{
    DocumentController controller;
    const EntityId id = controller.createLookup(QPointF());
    const auto base = LookupDefinition::create({0.0, 1.0}, {0.0, 1.0}, LookupKind::Continuous);
    const auto high = LookupDefinition::create({0.0, 1.0}, {2.0, 4.0}, LookupKind::Continuous);
    QVERIFY(base && high);
    const auto alternatives = LookupAlternatives::create({
        LookupAlternative(QStringLiteral("base"), QStringLiteral("Base"), *base),
        LookupAlternative(QStringLiteral("high"), QStringLiteral("High"), *high)}, QStringLiteral("base"));
    QVERIFY(alternatives && controller.setLookupAlternatives(id, *alternatives));
    const ElementSnapshot original = *controller.document().capture(id);

    const auto enterName = [](QPushButton *button, QDialog *owner, const QString &name) {
        QTimer::singleShot(0, owner, [name]() {
            auto *input = qobject_cast<QInputDialog *>(QApplication::activeModalWidget());
            QVERIFY(input);
            input->findChild<QLineEdit *>()->setText(name);
            input->accept();
        });
        button->click();
    };
    const auto acceptWarning = [](QAbstractButton *button, QDialog *owner) {
        QTimer::singleShot(0, owner, []() {
            if (auto *warning = qobject_cast<QMessageBox *>(QApplication::activeModalWidget()))
                warning->accept();
        });
        button->click();
    };

    ModelElementEditorDialog dialog(&controller, id);
    auto *combo = dialog.findChild<QComboBox *>(QStringLiteral("lookupAlternative"));
    auto *add = dialog.findChild<QPushButton *>(QStringLiteral("addLookupAlternative"));
    auto *rename = dialog.findChild<QPushButton *>(QStringLiteral("renameLookupAlternative"));
    auto *remove = dialog.findChild<QPushButton *>(QStringLiteral("removeLookupAlternative"));
    auto *defaultChoice = dialog.findChild<QCheckBox *>(QStringLiteral("lookupDefaultChoice"));
    auto *parameter = dialog.findChild<QCheckBox *>(QStringLiteral("modelParameter"));
    auto *points = dialog.findChild<QTableWidget *>(QStringLiteral("lookupPoints"));
    QVERIFY(combo && add && rename && remove && defaultChoice && parameter && points);
    QCOMPARE(combo->count(), 2);
    QVERIFY(defaultChoice->isChecked());
    QVERIFY(!defaultChoice->isEnabled());
    QVERIFY(parameter->isEnabled());
    QWidget *lookupPage = points->parentWidget();
    QCOMPARE(defaultChoice->mapTo(lookupPage, QPoint(0, 0)).x(), points->mapTo(lookupPage, QPoint(0, 0)).x());

    parameter->setChecked(true);
    QCOMPARE(defaultChoice->text(), QStringLiteral("Current choice"));
    enterName(add, &dialog, QStringLiteral("Medium"));
    QCOMPARE(combo->count(), 3);
    QCOMPARE(combo->currentText(), QStringLiteral("Medium"));
    const QString newKey = combo->currentData().toString();
    enterName(rename, &dialog, QStringLiteral("High"));
    QCOMPARE(combo->currentData().toString(), newKey);
    QCOMPARE(combo->currentText(), QStringLiteral("High [%1]").arg(newKey));
    defaultChoice->setChecked(true);
    acceptWarning(remove, &dialog);
    QCOMPARE(combo->count(), 3);

    combo->setCurrentIndex(0);
    emit combo->activated(0);
    defaultChoice->setChecked(true);
    const int middle = combo->findData(newKey);
    QVERIFY(middle >= 0);
    combo->setCurrentIndex(middle);
    emit combo->activated(middle);
    remove->click();
    QCOMPARE(combo->count(), 2);
    QCOMPARE(combo->currentText(), QStringLiteral("Base"));

    points->item(1, 0)->setText(QStringLiteral("-1"));
    const int highIndex = combo->findText(QStringLiteral("High"));
    QTimer::singleShot(0, &dialog, []() {
        if (auto *warning = qobject_cast<QMessageBox *>(QApplication::activeModalWidget()))
            warning->accept();
    });
    combo->setCurrentIndex(highIndex);
    emit combo->activated(highIndex);
    QCOMPARE(combo->currentText(), QStringLiteral("Base"));
    dialog.reject();
    QCOMPARE(*controller.document().capture(id), original);

    ModelElementEditorDialog accepted(&controller, id);
    combo = accepted.findChild<QComboBox *>(QStringLiteral("lookupAlternative"));
    defaultChoice = accepted.findChild<QCheckBox *>(QStringLiteral("lookupDefaultChoice"));
    parameter = accepted.findChild<QCheckBox *>(QStringLiteral("modelParameter"));
    parameter->setChecked(true);
    enterName(accepted.findChild<QPushButton *>(QStringLiteral("addLookupAlternative")), &accepted,
        QStringLiteral("Medium"));
    enterName(accepted.findChild<QPushButton *>(QStringLiteral("renameLookupAlternative")), &accepted,
        QStringLiteral("Middle"));
    defaultChoice->setChecked(true);
    const int commandCount = controller.undoStack().count();
    accepted.accept();
    QCOMPARE(accepted.result(), QDialog::Accepted);
    QCOMPARE(controller.undoStack().count(), commandCount + 1);
    const auto *lookup = dynamic_cast<const Lookup *>(controller.document().find(id));
    QVERIFY(lookup && lookup->isModelParameter());
    QCOMPARE(lookup->alternatives().choices().size(), 3);
    QCOMPARE(lookup->alternatives().defaultAlternative()->displayName(), QStringLiteral("Middle"));
    QCOMPARE(lookup->alternatives().choices()[0].definition(), *base);
    QCOMPARE(lookup->alternatives().choices()[1].definition(), *high);
    const LookupAlternatives applied = lookup->alternatives();
    controller.undoStack().undo();
    QCOMPARE(*controller.document().capture(id), original);
    controller.undoStack().redo();
    lookup = dynamic_cast<const Lookup *>(controller.document().find(id));
    QVERIFY(lookup && lookup->alternatives() == applied);

    DocumentController single;
    const EntityId singleId = single.createLookup(QPointF());
    ModelElementEditorDialog singleDialog(&single, singleId);
    QVERIFY(!singleDialog.findChild<QPushButton *>(QStringLiteral("removeLookupAlternative"))->isEnabled());
}

void TestEditor::lookupParameterChoiceEditorRevision()
{
    DocumentController controller;
    const EntityId id = controller.createLookup(QPointF());
    const auto base = LookupDefinition::create({0.0, 1.0}, {0.0, 1.0}, LookupKind::Continuous);
    const auto high = LookupDefinition::create({0.0, 1.0}, {2.0, 4.0}, LookupKind::Continuous);
    QVERIFY(base && high);
    const auto alternatives = LookupAlternatives::create({
        LookupAlternative(QStringLiteral("base"), QStringLiteral("Base"), *base),
        LookupAlternative(QStringLiteral("high"), QStringLiteral("High"), *high)}, QStringLiteral("base"));
    QVERIFY(alternatives && controller.setLookupAlternatives(id, *alternatives));
    QVERIFY(controller.setModelParameter(id, true));
    const quint64 definitionRevision = controller.definitionRevision();
    const quint64 planRevision = controller.planRevision();

    ModelElementEditorDialog dialog(&controller, id);
    auto *choice = dialog.findChild<QComboBox *>(QStringLiteral("lookupAlternative"));
    auto *current = dialog.findChild<QCheckBox *>(QStringLiteral("lookupDefaultChoice"));
    choice->setCurrentIndex(1);
    emit choice->activated(1);
    current->setChecked(true);
    dialog.accept();
    QCOMPARE(dialog.result(), QDialog::Accepted);
    const auto *lookup = dynamic_cast<const Lookup *>(controller.document().find(id));
    QVERIFY(lookup && lookup->isModelParameter());
    QCOMPARE(lookup->alternatives().defaultChoiceKey(), QStringLiteral("high"));
    QCOMPARE(controller.definitionRevision(), definitionRevision);
    QCOMPARE(controller.planRevision(), planRevision);
}

void TestEditor::modifierDragOperations()
{
    DocumentController controller;
    DiagramScene scene(&controller);
    const EntityId stock = controller.createVariable(ElementKind::Stock, QPointF());
    auto drag = [&scene](const QPointF &start, const QPointF &end, Qt::KeyboardModifiers modifiers) {
        QGraphicsSceneMouseEvent press(QEvent::GraphicsSceneMousePress);
        press.setButton(Qt::LeftButton);
        press.setButtons(Qt::LeftButton);
        press.setModifiers(modifiers);
        press.setScenePos(start);
        QApplication::sendEvent(&scene, &press);
        QGraphicsSceneMouseEvent move(QEvent::GraphicsSceneMouseMove);
        move.setButtons(Qt::LeftButton);
        move.setModifiers(modifiers);
        move.setLastScenePos(start);
        move.setScenePos(end);
        QApplication::sendEvent(&scene, &move);
        QGraphicsSceneMouseEvent release(QEvent::GraphicsSceneMouseRelease);
        release.setButton(Qt::LeftButton);
        release.setModifiers(modifiers);
        release.setScenePos(end);
        QApplication::sendEvent(&scene, &release);
    };

    drag(QPointF(), QPointF(100.0, 80.0), Qt::ShiftModifier);
    QCOMPARE(controller.document().view(kDefaultViewId).position(stock), Vec2({100.0, 0.0}));
    drag(QPointF(100.0, 0.0), QPointF(200.0, 80.0), Qt::ControlModifier | Qt::ShiftModifier);
    QCOMPARE(controller.document().view(kDefaultViewId).position(stock), Vec2({100.0, 0.0}));
    const QVector<EntityId> selected = scene.selectedElementIds();
    QCOMPARE(selected.size(), std::size_t(1));
    QVERIFY(selected.front() != stock);
    const EntityId copy = selected.front();
    QCOMPARE(controller.document().view(kDefaultViewId).position(copy), Vec2({200.0, 0.0}));
    controller.undoStack().undo();
    QVERIFY(controller.document().find(copy) == nullptr);
    QCOMPARE(controller.document().view(kDefaultViewId).position(stock), Vec2({100.0, 0.0}));
    controller.undoStack().redo();
    QVERIFY(controller.document().find(copy));

    drag(QPointF(200.0, 0.0), QPointF(260.0, 80.0), Qt::ControlModifier);
    const QVector<EntityId> secondSelection = scene.selectedElementIds();
    QCOMPARE(secondSelection.size(), std::size_t(1));
    const EntityId secondCopy = secondSelection.front();
    QVERIFY(secondCopy != copy);
    QCOMPARE(controller.document().view(kDefaultViewId).position(copy), Vec2({200.0, 0.0}));
    QCOMPARE(controller.document().view(kDefaultViewId).position(secondCopy), Vec2({260.0, 80.0}));
    drag(QPointF(260.0, 80.0), QPointF(300.0, 200.0), Qt::ShiftModifier);
    QCOMPARE(controller.document().view(kDefaultViewId).position(secondCopy), Vec2({260.0, 200.0}));
}

void TestEditor::ctrlDragCopyPreview()
{
    DocumentController controller;
    DiagramScene scene(&controller);
    const EntityId stock = controller.createVariable(ElementKind::Stock, QPointF());
    DiagramItem *item = scene.item(stock);
    QVERIFY(item);

    QGraphicsSceneMouseEvent press(QEvent::GraphicsSceneMousePress);
    press.setButton(Qt::LeftButton);
    press.setButtons(Qt::LeftButton);
    press.setModifiers(Qt::ControlModifier);
    press.setScenePos(QPointF());
    QApplication::sendEvent(&scene, &press);
    QGraphicsSceneMouseEvent move(QEvent::GraphicsSceneMouseMove);
    move.setButtons(Qt::LeftButton);
    move.setModifiers(Qt::ControlModifier);
    move.setLastScenePos(QPointF());
    move.setScenePos(QPointF(100.0, 80.0));
    QApplication::sendEvent(&scene, &move);

    QCOMPARE(item->pos(), QPointF());
    DiagramItem *ghost = nullptr;
    for (QGraphicsItem *sceneItem : scene.items()) {
        auto *candidate = dynamic_cast<DiagramItem *>(sceneItem);
        if (candidate && candidate->objectName() == QStringLiteral("copyDragPreview"))
            ghost = candidate;
    }
    QVERIFY(ghost);
    QCOMPARE(ghost->pos(), QPointF(100.0, 80.0));
    QVERIFY(ghost->opacity() < 1.0);

    QGraphicsSceneMouseEvent release(QEvent::GraphicsSceneMouseRelease);
    release.setButton(Qt::LeftButton);
    release.setModifiers(Qt::ControlModifier);
    release.setScenePos(QPointF(100.0, 80.0));
    QApplication::sendEvent(&scene, &release);

    for (QGraphicsItem *sceneItem : scene.items()) {
        if (auto *candidate = dynamic_cast<DiagramItem *>(sceneItem))
            QVERIFY(candidate->objectName() != QStringLiteral("copyDragPreview"));
    }
    QCOMPARE(controller.document().view(kDefaultViewId).position(stock), Vec2({0.0, 0.0}));
    const QVector<EntityId> selected = scene.selectedElementIds();
    QCOMPARE(selected.size(), std::size_t(1));
    QVERIFY(selected.front() != stock);
    QCOMPARE(controller.document().view(kDefaultViewId).position(selected.front()), Vec2({100.0, 80.0}));

    const auto dragEvent = [&scene](QEvent::Type type, const QPointF &position, const QPointF &lastPosition,
                                Qt::KeyboardModifiers modifiers) {
        QGraphicsSceneMouseEvent event(type);
        event.setButton(Qt::LeftButton);
        event.setButtons(type == QEvent::GraphicsSceneMouseRelease ? Qt::NoButton : Qt::LeftButton);
        event.setModifiers(modifiers);
        event.setScenePos(position);
        event.setLastScenePos(lastPosition);
        QApplication::sendEvent(&scene, &event);
    };
    const auto ghostPosition = [&scene]() -> QPointF {
        for (QGraphicsItem *sceneItem : scene.items()) {
            if (auto *candidate = dynamic_cast<DiagramItem *>(sceneItem))
                if (candidate->objectName() == QStringLiteral("copyDragPreview"))
                    return candidate->pos();
        }
        return {};
    };

    dragEvent(QEvent::GraphicsSceneMousePress, QPointF(), QPointF(), Qt::ControlModifier);
    dragEvent(QEvent::GraphicsSceneMouseMove, QPointF(100.0, 80.0), QPointF(), Qt::ControlModifier);
    QCOMPARE(item->cursor().shape(), Qt::DragCopyCursor);
    QCOMPARE(item->pos(), QPointF());
    QCOMPARE(ghostPosition(), QPointF(100.0, 80.0));
    dragEvent(QEvent::GraphicsSceneMouseMove, QPointF(160.0, 80.0), QPointF(100.0, 80.0), Qt::NoModifier);
    QCOMPARE(item->cursor().shape(), Qt::ClosedHandCursor);
    QCOMPARE(ghostPosition(), QPointF());
    QCOMPARE(item->pos(), QPointF(160.0, 80.0));
    dragEvent(QEvent::GraphicsSceneMouseMove, QPointF(240.0, 80.0), QPointF(160.0, 80.0), Qt::ControlModifier);
    QCOMPARE(item->cursor().shape(), Qt::DragCopyCursor);
    QCOMPARE(item->pos(), QPointF());
    QCOMPARE(ghostPosition(), QPointF(240.0, 80.0));
    dragEvent(QEvent::GraphicsSceneMouseRelease, QPointF(240.0, 80.0), QPointF(240.0, 80.0), Qt::ControlModifier);
    QCOMPARE(item->cursor().shape(), Qt::OpenHandCursor);
    QCOMPARE(controller.document().view(kDefaultViewId).position(stock), Vec2({0.0, 0.0}));
    const QVector<EntityId> secondCopy = scene.selectedElementIds();
    QCOMPARE(secondCopy.size(), std::size_t(1));
    QCOMPARE(controller.document().view(kDefaultViewId).position(secondCopy.front()), Vec2({240.0, 80.0}));

    dragEvent(QEvent::GraphicsSceneMousePress, QPointF(), QPointF(), Qt::NoModifier);
    dragEvent(QEvent::GraphicsSceneMouseMove, QPointF(60.0, 60.0), QPointF(), Qt::ControlModifier);
    QCOMPARE(item->pos(), QPointF());
    dragEvent(QEvent::GraphicsSceneMouseMove, QPointF(120.0, 60.0), QPointF(60.0, 60.0), Qt::NoModifier);
    dragEvent(QEvent::GraphicsSceneMouseRelease, QPointF(120.0, 60.0), QPointF(120.0, 60.0), Qt::NoModifier);
    QCOMPARE(controller.document().view(kDefaultViewId).position(stock), Vec2({120.0, 60.0}));
    QCOMPARE(scene.selectedElementIds().size(), std::size_t(1));
    QVERIFY(scene.selectedElementIds().front() == stock);
}

void TestEditor::fileDropOpen()
{
    QTemporaryDir directory;
    QVERIFY(directory.isValid());
    const QString path = directory.filePath(QStringLiteral("\u62D6\u653E\u6A21\u578B.qds"));
    Document document;
    const EntityId stock = document.createVariable(kDefaultViewId, ElementKind::Stock, {10.0, 20.0});
    document.rename(stock, "\u4E2D\u6587\u5E93\u5B58");
    QString error;
    QVERIFY2(qds::io::DocumentFile::save(path, document, qds::io::Workspace {}, &error), qPrintable(error));

    MainWindow window;
    DiagramView *view = window.findChild<DiagramView *>();
    DiagramScene *scene = window.findChild<DiagramScene *>();
    QVERIFY(view && scene);
    QMimeData data;
    data.setUrls({QUrl::fromLocalFile(path)});
    QDragEnterEvent enter(QPoint(20, 20), Qt::CopyAction, &data, Qt::LeftButton, Qt::NoModifier);
    QApplication::sendEvent(view->viewport(), &enter);
    QVERIFY(enter.isAccepted());
    QDropEvent drop(QPoint(20, 20), Qt::CopyAction, &data, Qt::LeftButton, Qt::NoModifier);
    QApplication::sendEvent(view->viewport(), &drop);
    QVERIFY(drop.isAccepted());
    QVERIFY(window.windowTitle().startsWith(QStringLiteral("\u62D6\u653E\u6A21\u578B[*]")));
    QVERIFY(!window.windowTitle().contains(QStringLiteral(".qds")));
    QVERIFY(scene->item(1));
    QCOMPARE(scene->selectedModelElement(), nullptr);
    QCOMPARE(scene->findElements(QStringLiteral("\u4E2D\u6587\u5E93\u5B58")).size(), std::size_t(1));

    const QString plainPath = directory.filePath(QStringLiteral("plain.xmile"));
    QFile plainFile(plainPath);
    QVERIFY(plainFile.open(QIODevice::WriteOnly));
    plainFile.write("<xmile version=\"1.1\"><model><variables>"
                    "<stock name=\"Plain\"><eqn>1</eqn></stock>"
                    "</variables></model></xmile>");
    plainFile.close();
    data.setUrls({QUrl::fromLocalFile(plainPath)});
    QDragEnterEvent plainEnter(QPoint(20, 20), Qt::CopyAction, &data, Qt::LeftButton, Qt::NoModifier);
    QApplication::sendEvent(view->viewport(), &plainEnter);
    QVERIFY(plainEnter.isAccepted());
    QDropEvent plainDrop(QPoint(20, 20), Qt::CopyAction, &data, Qt::LeftButton, Qt::NoModifier);
    QApplication::sendEvent(view->viewport(), &plainDrop);
    QVERIFY(plainDrop.isAccepted());
    QVERIFY(window.windowTitle().startsWith(QStringLiteral("plain[*]")));
    QCOMPARE(scene->findElements(QStringLiteral("Plain")).size(), std::size_t(1));

    QCoreApplication::setAttribute(Qt::AA_DontUseNativeDialogs, true);
    QTimer::singleShot(0, &window, [&window]() {
        auto *dialog = qobject_cast<QFileDialog *>(QApplication::activeModalWidget());
        QVERIFY(dialog);
        QCOMPARE(QFileInfo(dialog->selectedFiles().value(0)).fileName(), QStringLiteral("plain.qds"));
        dialog->reject();
    });
    window.findChild<QAction *>(QStringLiteral("saveAsAction"))->trigger();
    QCoreApplication::setAttribute(Qt::AA_DontUseNativeDialogs, false);

    QMimeData invalid;
    invalid.setUrls({QUrl::fromLocalFile(directory.filePath(QStringLiteral("not-model.txt")))});
    QDragEnterEvent rejected(QPoint(20, 20), Qt::CopyAction, &invalid, Qt::LeftButton, Qt::NoModifier);
    QApplication::sendEvent(view->viewport(), &rejected);
    QVERIFY(!rejected.isAccepted());
}

void TestEditor::mdlOpenAndDrop()
{
    MainWindow opened;
    QVERIFY(opened.openFile(QStringLiteral(QDS_TEACUP_MDL_PATH)));
    QVERIFY(opened.windowTitle().startsWith(QStringLiteral("teacup[*]")));
    QVERIFY(!opened.windowTitle().contains(QStringLiteral(".mdl")));
    auto *openedScene = opened.findChild<DiagramScene *>();
    QVERIFY(openedScene);
    QCOMPARE(openedScene->findElements(QStringLiteral("Teacup Temperature")).size(), std::size_t(1));
    QCOMPARE(openedScene->findElements(QStringLiteral("Heat Loss to Room")).size(), std::size_t(1));

    MainWindow dropped;
    auto *view = dropped.findChild<DiagramView *>();
    auto *scene = dropped.findChild<DiagramScene *>();
    QVERIFY(view && scene);
    QMimeData data;
    data.setUrls({QUrl::fromLocalFile(QStringLiteral(QDS_TEACUP_MDL_PATH))});
    QDragEnterEvent enter(QPoint(20, 20), Qt::CopyAction, &data, Qt::LeftButton, Qt::NoModifier);
    QApplication::sendEvent(view->viewport(), &enter);
    QVERIFY(enter.isAccepted());
    QDropEvent drop(QPoint(20, 20), Qt::CopyAction, &data, Qt::LeftButton, Qt::NoModifier);
    QApplication::sendEvent(view->viewport(), &drop);
    QVERIFY(drop.isAccepted());
    QVERIFY(dropped.windowTitle().startsWith(QStringLiteral("teacup[*]")));
    QCOMPARE(scene->findElements(QStringLiteral("Teacup Temperature")).size(), std::size_t(1));
}

void TestEditor::applicationVersion()
{
    const QString version = QStringLiteral(QDS_APPLICATION_VERSION);
    const QRegularExpression versionPattern(QStringLiteral("^0\\.9\\.0(?:\\.[0-9]+)?$"));
    QVERIFY(versionPattern.match(version).hasMatch());

    MainWindow window;
    QVERIFY(window.windowTitle().endsWith(QStringLiteral("ZhiChangSim ") + version));
    auto *documents = window.findChild<DocumentController *>();
    QVERIFY(documents);
    documents->createVariable(ElementKind::Variable, QPointF());
    QVERIFY(window.isWindowModified());
}

void TestEditor::documentTitlesAndSaveNames()
{
    MainWindow first;
    MainWindow second;
    QVERIFY(first.windowTitle().endsWith(QStringLiteral("ZhiChangSim ") + QStringLiteral(QDS_APPLICATION_VERSION)));
    const QRegularExpression pattern(QStringLiteral("^Untitled (\\d+)\\[\\*\\]"));
    const QRegularExpressionMatch firstMatch = pattern.match(first.windowTitle());
    const QRegularExpressionMatch secondMatch = pattern.match(second.windowTitle());
    QVERIFY(firstMatch.hasMatch() && secondMatch.hasMatch());
    const int firstNumber = firstMatch.captured(1).toInt();
    QCOMPARE(secondMatch.captured(1).toInt(), firstNumber + 1);
    second.findChild<QAction *>(QStringLiteral("newAction"))->trigger();
    const QRegularExpressionMatch newMatch = pattern.match(second.windowTitle());
    QVERIFY(newMatch.hasMatch());
    QCOMPARE(newMatch.captured(1).toInt(), firstNumber + 2);

    QCoreApplication::setAttribute(Qt::AA_DontUseNativeDialogs, true);
    QTimer::singleShot(0, &second, [&second, firstNumber]() {
        auto *dialog = qobject_cast<QFileDialog *>(QApplication::activeModalWidget());
        QVERIFY(dialog);
        QCOMPARE(QFileInfo(dialog->selectedFiles().value(0)).fileName(),
                 QStringLiteral("Untitled %1.qds").arg(firstNumber + 2));
        dialog->reject();
    });
    second.findChild<QAction *>(QStringLiteral("saveAsAction"))->trigger();
    QCoreApplication::setAttribute(Qt::AA_DontUseNativeDialogs, false);
}

void TestEditor::pngExportAndClipboard()
{
    DocumentController controller;
    DiagramScene scene(&controller);
    const EntityId stock = controller.createVariable(ElementKind::Stock, QPointF());
    const EntityId auxiliary = controller.createVariable(ElementKind::Variable, QPointF(300.0, 0.0));
    const EntityId connector = controller.createConnector(stock, auxiliary);
    auto *arrow = dynamic_cast<ArrowItem *>(scene.item(connector));
    arrow->setSelected(true);
    auto visibleHandleCount = [&scene]() {
        int count = 0;
        for (QGraphicsItem *item : scene.items()) {
            const auto *handle = qgraphicsitem_cast<ControlPointHandle *>(item);
            if (handle && handle->isVisible())
                ++count;
        }
        return count;
    };
    const int handlesBefore = visibleHandleCount();
    QVERIFY(handlesBefore > 0);
    const QImage rendered = scene.renderImage();
    QVERIFY(!rendered.isNull());
    QCOMPARE(rendered.pixelColor(0, 0), diagram_palette::CanvasBackgroundColor);
    QCOMPARE(rendered.width(), qCeil(scene.contentRect().width() * 2.0));
    QCOMPARE(rendered.height(), qCeil(scene.contentRect().height() * 2.0));
    int selectionPixels = 0;
    int contentPixels = 0;
    for (int y = 0; y < rendered.height(); ++y) {
        for (int x = 0; x < rendered.width(); ++x) {
            const QColor color = rendered.pixelColor(x, y);
            selectionPixels += color == diagram_palette::SelectionColor ? 1 : 0;
            contentPixels += color != diagram_palette::CanvasBackgroundColor ? 1 : 0;
        }
    }
    QCOMPARE(selectionPixels, 0);
    QVERIFY(contentPixels > 0);
    QVERIFY(scene.gridVisible());
    QVERIFY(arrow->isSelected());
    QCOMPARE(visibleHandleCount(), handlesBefore);

    MainWindow window;
    auto *windowController = window.findChild<DocumentController *>();
    auto *windowScene = window.findChild<DiagramScene *>();
    QVERIFY(windowController && windowScene);
    const EntityId copiedStock = windowController->createVariable(ElementKind::Stock, QPointF());
    windowController->createVariable(ElementKind::Stock, QPointF(1000.0, 0.0));
    const EntityId overlappingAuxiliary = windowController->createVariable(ElementKind::Variable, QPointF(65.0, 35.0));
    windowScene->item(copiedStock)->setSelected(true);
    QVERIFY(window.findChild<QAction *>(QStringLiteral("exportPngAction")));
    QVERIFY(window.findChild<QAction *>(QStringLiteral("copyPngAction")));
    QTemporaryDir directory;
    QVERIFY(directory.isValid());
    const QString path = directory.filePath(QStringLiteral("diagram.png"));
    QVERIFY(window.exportPng(path));
    QImageReader reader(path);
    QCOMPARE(reader.format(), QByteArray("png"));
    const QImage exported = reader.read();
    QVERIFY(!exported.isNull());
    QCOMPARE(exported.size(), windowScene->renderImage().size());

    QMimeData previousClipboard;
    const QMimeData *clipboardData = QApplication::clipboard()->mimeData();
    if (clipboardData) {
        for (const QString &format : clipboardData->formats())
            previousClipboard.setData(format, clipboardData->data(format));
    }
    window.copyPng();
    const QImage copied = QApplication::clipboard()->image();
    QVERIFY(!copied.isNull());
    QCOMPARE(copied.size(), windowScene->renderImage(true).size());
    QVERIFY(copied.width() < windowScene->renderImage().width());
    const auto imagePoint = [](const QImage &image, const QRectF &bounds, const QPointF &scenePosition) {
        const QPointF local = scenePosition - bounds.topLeft();
        return QPoint(qFloor(local.x() * image.width() / bounds.width()),
                      qFloor(local.y() * image.height() / bounds.height()));
    };
    const QPointF overlappingCenter = windowScene->item(overlappingAuxiliary)->center();
    QCOMPARE(copied.pixelColor(imagePoint(copied, windowScene->contentRect(true), overlappingCenter)),
             diagram_palette::CanvasBackgroundColor);
    QVERIFY(exported.pixelColor(imagePoint(exported, windowScene->contentRect(), overlappingCenter))
            != diagram_palette::CanvasBackgroundColor);
    windowScene->clearSelection();
    window.copyPng();
    QCOMPARE(QApplication::clipboard()->image(), copied);
    auto *restoreClipboard = new QMimeData;
    for (const QString &format : previousClipboard.formats())
        restoreClipboard->setData(format, previousClipboard.data(format));
    QApplication::clipboard()->setMimeData(restoreClipboard);
}

void TestEditor::workspaceRestore()
{
    MainWindow window;
    auto *controller = window.findChild<DocumentController *>();
    auto *view = window.findChild<DiagramView *>();
    QVERIFY(controller && view);
    controller->createVariable(ElementKind::Stock, QPointF());
    view->zoomIn();
    view->centerOn(QPointF(123.5, 456.25));
    const double expectedZoom = view->transform().m11();
    const QPointF expectedCenter = view->mapToScene(view->viewport()->rect().center());
    QTemporaryDir directory;
    QVERIFY(directory.isValid());
    const QString path = directory.filePath(QStringLiteral("workspace.qds"));
    QVERIFY(window.saveFile(path));

    Document document;
    qds::io::Workspace workspace;
    QString error;
    QVERIFY2(qds::io::DocumentFile::open(path, document, workspace, &error), qPrintable(error));
    QCOMPARE(workspace.views.size(), 1);
    const qds::io::ViewWorkspace savedViewport = workspace.views.front();
    QVERIFY(savedViewport.hasViewport);
    QCOMPARE(savedViewport.zoom, expectedZoom);
    QVERIFY(qAbs(savedViewport.center.x - expectedCenter.x()) < 1e-9);
    QVERIFY(qAbs(savedViewport.center.y - expectedCenter.y()) < 1e-9);

    MainWindow restored;
    auto *restoredView = restored.findChild<DiagramView *>();
    QVERIFY(restoredView);
    QVERIFY(restored.openFile(path));
    QCOMPARE(restoredView->transform().m11(), expectedZoom);
    const QPointF center = restoredView->mapToScene(restoredView->viewport()->rect().center());
    QVERIFY2(QLineF(center, expectedCenter).length() < 4.0,
        qPrintable(QStringLiteral("actual=%1,%2 expected=%3,%4")
            .arg(center.x()).arg(center.y()).arg(expectedCenter.x()).arg(expectedCenter.y())));
}

void TestEditor::simulationControls()
{
    MainWindow window;
    auto *simulation = window.findChild<SimulationController *>();
    auto *runName = window.findChild<QComboBox *>("runNameCombo");
    auto *runAction = window.findChild<QAction *>("runAction");
    auto *cancelAction = window.findChild<QAction *>("cancelAction");
    QVERIFY(simulation && runName && runAction && cancelAction);
    QVERIFY(runName->isEditable());
    QCOMPARE(runName->currentText(), QStringLiteral("Run1"));
    QVERIFY(runAction->isEnabled());
    QVERIFY(!cancelAction->isEnabled());

    runName->setCurrentText("equilib");
    QTest::keyClick(runName->lineEdit(), Qt::Key_Return);
    QTRY_COMPARE(simulation->status(), SimulationSessionStatus::Completed);
    QTRY_VERIFY(!simulation->isBusy());
    QCOMPARE(simulation->lastRunName(), QStringLiteral("equilib"));
    QCOMPARE(simulation->runs().size(), 1);
    QVERIFY(runName->findText(QStringLiteral("equilib")) >= 0);
    QCOMPARE(runName->currentText(), QStringLiteral("equilib"));
    runName->setCurrentText(QStringLiteral("equilib"));
    QCOMPARE(runName->currentText(), QStringLiteral("equilib"));
    QVERIFY(runAction->isEnabled());
    QVERIFY(!cancelAction->isEnabled());

    runName->setCurrentText("growth");
    runAction->trigger();
    QTRY_COMPARE(simulation->status(), SimulationSessionStatus::Completed);
    QTRY_VERIFY(!simulation->isBusy());
    QCOMPARE(simulation->runs().size(), 2);
    QCOMPARE(runName->currentText(), QStringLiteral("growth"));
    runName->setCurrentText(QStringLiteral("growth"));

    QTimer::singleShot(0, &window, []() {
        if (auto *message = qobject_cast<QMessageBox *>(QApplication::activeModalWidget()))
            message->button(QMessageBox::No)->click();
    });
    runAction->trigger();
    QApplication::processEvents();
    QCOMPARE(simulation->runs().size(), 2);

    const RunId previousId = simulation->runs().front().id();
    QTimer::singleShot(0, &window, []() {
        if (auto *message = qobject_cast<QMessageBox *>(QApplication::activeModalWidget()))
            message->button(QMessageBox::Yes)->click();
    });
    runAction->trigger();
    QTRY_COMPARE(simulation->status(), SimulationSessionStatus::Completed);
    QTRY_VERIFY(!simulation->isBusy());
    QCOMPARE(simulation->runs().size(), 2);
    QVERIFY(simulation->runs().front().id() != previousId);

    auto *documents = window.findChild<DocumentController *>();
    QVERIFY(documents);
    QVERIFY(documents->setSimulationSettings({0.0, 100000.0, 1.0, 1.0}));
    runName->setCurrentText("long");
    runAction->trigger();
    QVERIFY(cancelAction->isEnabled());
    cancelAction->trigger();
    QTRY_COMPARE(simulation->status(), SimulationSessionStatus::Cancelled);
    QTRY_VERIFY(!simulation->isBusy());
    QVERIFY(runAction->isEnabled());
    QVERIFY(!cancelAction->isEnabled());

    const EntityId invalidStock = documents->createVariable(ElementKind::Stock, QPointF());
    runName->setCurrentText("invalid");
    runAction->trigger();
    QCOMPARE(simulation->status(), SimulationSessionStatus::Failed);
    auto *issuesDock = window.findChild<QDockWidget *>(QStringLiteral("issuesDock"));
    auto *issues = issuesDock ? issuesDock->findChild<QListWidget *>() : nullptr;
    QVERIFY(issues && issues->count() > 0);
    QListWidgetItem *stockIssue = nullptr;
    for (int row = 0; row < issues->count(); ++row) {
        QListWidgetItem *item = issues->item(row);
        if (item->data(Qt::UserRole).toULongLong() == invalidStock) {
            stockIssue = item;
            break;
        }
    }
    QVERIFY(stockIssue);
    QCOMPARE(stockIssue->data(Qt::UserRole).type(), QVariant::ULongLong);
    auto *scene = window.findChild<DiagramScene *>();
    QVERIFY(scene);
    emit issues->itemDoubleClicked(stockIssue);
    QVERIFY(scene->item(invalidStock)->isSelected());
}

void TestEditor::externalDataAnalysisActions()
{
    QTemporaryDir directory;
    QVERIFY(directory.isValid());
    QString path = directory.filePath(QStringLiteral("input.csv"));
    QFile file(path);
    QByteArray content("Time,0,1\nData,3,5\n");
    QVERIFY(file.open(QIODevice::WriteOnly));
    QCOMPARE(file.write(content), content.size());
    file.close();
    path = QDir::fromNativeSeparators(path);

    Document model;
    const EntityId input = model.createVariable(kDefaultViewId, ElementKind::Data);
    model.rename(input, "input");
    model.setEquation(input, QStringLiteral("GET_DIRECT_DATA('%1', '', '1', 'B2')").arg(path));
    model.setSimulationSettings({0.0, 1.0, 1.0, 1.0});
    MainWindow window;
    auto *documents = window.findChild<DocumentController *>();
    auto *simulation = window.findChild<SimulationController *>();
    auto *runAction = window.findChild<QAction *>(QStringLiteral("runAction"));
    auto *reloadAction = window.findChild<QAction *>(QStringLiteral("reloadExternalDataAction"));
    auto *runName = window.findChild<QComboBox *>(QStringLiteral("runNameCombo"));
    QVERIFY(documents && simulation && runAction && !reloadAction && runName);
    documents->replaceDocument(std::move(model));
    runAction->trigger();
    QTRY_COMPARE(simulation->status(), SimulationSessionStatus::Completed);
    QTRY_VERIFY(!simulation->isBusy());
    QCOMPARE(simulation->lastRun()->series("input"), (QVector<double> {3.0, 5.0}));
    const SimulationRun original = *simulation->lastRun();

    content = "Time,0,1\nData,30,50\n";
    QVERIFY(file.open(QIODevice::WriteOnly | QIODevice::Truncate));
    QCOMPARE(file.write(content), content.size());
    file.close();
    runName->setCurrentText(QStringLiteral("new analysis"));
    runAction->trigger();
    QTRY_COMPARE(simulation->status(), SimulationSessionStatus::Completed);
    QTRY_VERIFY(!simulation->isBusy());
    QCOMPARE(simulation->lastRun()->series("input"), (QVector<double> {30.0, 50.0}));
    QCOMPARE(simulation->compilationCount(), quint64(1));
    QCOMPARE(simulation->dataPreparationCount(), quint64(2));
    QCOMPARE(simulation->externalDataAnalysisCount(), quint64(2));
    QCOMPARE(simulation->externalFileReadCount(), quint64(2));
    QCOMPARE(original.series("input"), (QVector<double> {3.0, 5.0}));
}

void TestEditor::mdlStyleUiSimulation()
{
    MainWindow window;
    window.resize(1200, 800);
    window.show();
    QVERIFY(QTest::qWaitForWindowExposed(&window));
    auto *scene = window.findChild<DiagramScene *>();
    auto *view = window.findChild<DiagramView *>();
    auto *toolbar = window.findChild<QToolBar *>(QStringLiteral("editToolBar"));
    auto *controller = window.findChild<DocumentController *>();
    QVERIFY(scene && view && toolbar && controller);

    const auto place = [&](const QString &tool, const QPointF &position) {
        QAction *action = editorToolAction(window, tool);
        QVERIFY(action);
        QWidget *button = toolbar->widgetForAction(action);
        QVERIFY(button);
        QTest::mouseClick(button, Qt::LeftButton, Qt::NoModifier, button->rect().center());
        clickScene(*view, position);
    };
    const auto select = [&](const QString &name) {
        const ModelElement *element = controller->document().findByName(name);
        QVERIFY2(element, qPrintable(name));
        clickScene(*view, scene->item(element->id())->center());
    };
    place(QStringLiteral("Variable"), QPointF(100.0, 100.0));
    place(QStringLiteral("Stock"), QPointF(450.0, 100.0));
    QTest::mouseClick(toolbar->widgetForAction(editorToolAction(window, QStringLiteral("Select"))), Qt::LeftButton);
    select(QStringLiteral("Variable1"));
    editSelectedFormula(window, QStringLiteral("Birth Rate"), QStringLiteral("0.1"));
    select(QStringLiteral("Stock1"));
    editSelectedFormula(window, QStringLiteral("Total Population"), QStringLiteral("100"));
    QVERIFY(!controller->document().findByName("Variable1"));
    QVERIFY(controller->document().findByName("Birth Rate"));

    QAction *flowAction = editorToolAction(window, QStringLiteral("Flow"));
    QTest::mouseClick(toolbar->widgetForAction(flowAction), Qt::LeftButton);
    const ModelElement *stock = controller->document().findByName("Total Population");
    clickConnection(*view, QPointF(200.0, 350.0), scene->item(stock->id())->center());
    QTest::mouseClick(toolbar->widgetForAction(editorToolAction(window, QStringLiteral("Select"))), Qt::LeftButton);
    select(QStringLiteral("Flow1"));
    editSelectedFormula(window, QStringLiteral("Birth Flow"), QStringLiteral("Birth Rate * Total Population"));
    QCOMPARE(controller->document().findByName("Birth Flow")->equation(),
        QStringLiteral("Birth Rate * Total Population"));
    QCOMPARE(controller->document().findByName("Birth Flow")->formula().parsedSource(),
        QStringLiteral("birth_rate * total_population"));

    QTimer::singleShot(0, &window, []() {
        auto *dialog = qobject_cast<SettingsDialog *>(QApplication::activeModalWidget());
        if (!dialog)
            return;
        auto *stop = dialog->findChild<QDoubleSpinBox *>(QStringLiteral("finalTime"));
        auto *time_step = dialog->findChild<QDoubleSpinBox *>(QStringLiteral("timeStep"));
        auto *save = dialog->findChild<QDoubleSpinBox *>(QStringLiteral("savePeriod"));
        auto *method = dialog->findChild<QComboBox *>(QStringLiteral("integrationMethod"));
        if (!stop || !time_step || !save || !method)
            return;
        stop->setValue(2.0);
        time_step->setValue(1.0);
        save->setValue(1.0);
        method->setCurrentIndex(0);
        dialog->accept();
    });
    window.findChild<QAction *>(QStringLiteral("simulationSettingsAction"))->trigger();
    QApplication::processEvents();
    QCOMPARE(controller->document().simulationSettings().finalTime(), 2.0);
    QCOMPARE(controller->document().simulationSettings().integrationMethod(), IntegrationMethod::Euler);
    QCOMPARE(controller->document().simulationSettings().timeStep(), 1.0);
    QCOMPARE(controller->document().simulationSettings().savePeriod(), 1.0);

    QTemporaryDir directory;
    QVERIFY(directory.isValid());
    const QString path = directory.filePath(QStringLiteral("ui-names.qds"));
    const auto runAndVerify = [&](MainWindow &target) {
        auto *targetScene = target.findChild<DiagramScene *>();
        auto *targetView = target.findChild<DiagramView *>();
        auto *targetController = target.findChild<DocumentController *>();
        auto *simulation = target.findChild<SimulationController *>();
        const ModelElement *element = targetController->document().findByName("Total Population");
        QVERIFY(element);
        clickScene(*targetView, targetScene->item(element->id())->center());
        simulation->setWorkbenchVariable(element->id());
        target.findChild<QComboBox *>(QStringLiteral("runNameCombo"))->setCurrentText(QStringLiteral("UI Run"));
        if (simulation->hasRunName(QStringLiteral("UI Run"))) {
            QTimer::singleShot(0, &target, []() {
                auto *message = qobject_cast<QMessageBox *>(QApplication::activeModalWidget());
                QVERIFY(message);
                message->button(QMessageBox::Yes)->click();
            });
        }
        target.findChild<QAction *>(QStringLiteral("runAction"))->trigger();
        QTRY_COMPARE(simulation->status(), SimulationSessionStatus::Completed);
        QTRY_VERIFY(!simulation->isBusy());
        QVERIFY(simulation->lastRun());
        QCOMPARE(simulation->lastRun()->series(QStringLiteral("total_population")), (QVector<double> {100.0, 110.0, 121.0}));
        target.findChild<QAction *>(QStringLiteral("tableAction"))->trigger();
        auto *table = target.findChild<SeriesTable *>(QStringLiteral("resultsTable"));
        QVERIFY(table);
        QTRY_COMPARE(table->rowCount(), 3);
        QCOMPARE(table->horizontalHeaderItem(1)->text(), QStringLiteral("UI Run"));
        for (int row = 0; row < 3; ++row) {
            QCOMPARE(table->item(row, 0)->text().toDouble(), double(row));
            QCOMPARE(table->item(row, 1)->text().toDouble(), row == 0 ? 100.0 : row == 1 ? 110.0 : 121.0);
        }
        auto *title = target.findChild<QLabel *>(QStringLiteral("resultsTableTitle"));
        QVERIFY(title);
        QCOMPARE(title->text(), QStringLiteral("Total Population"));
    };
    runAndVerify(window);
    QVERIFY(window.saveFile(path));

    MainWindow reopened;
    reopened.resize(1200, 800);
    reopened.show();
    QVERIFY(QTest::qWaitForWindowExposed(&reopened));
    QVERIFY(reopened.openFile(path));
    auto *restored = reopened.findChild<DocumentController *>();
    QCOMPARE(restored->document().findByName("Birth Flow")->equation(),
        QStringLiteral("Birth Rate * Total Population"));
    QCOMPARE(restored->document().findByName("Birth Flow")->formula().parsedSource(),
        QStringLiteral("birth_rate * total_population"));
    runAndVerify(reopened);
}

void TestEditor::lockAndModelParameterSlider()
{
    MainWindow window;
    window.show();
    QVERIFY(QTest::qWaitForWindowExposed(&window));
    auto *controller = window.findChild<DocumentController *>();
    auto *scene = window.findChild<DiagramScene *>();
    auto *lockAction = window.findChild<QAction *>(QStringLiteral("lockAction"));
    QVERIFY(controller && scene && lockAction);
    const EntityId literal = controller->createVariable(ElementKind::Variable, QPointF());
    controller->renameElement(literal, "rate");
    controller->setEquation(literal, "2");
    QVERIFY(controller->setModelParameter(literal, true));
    ModelElementEditorDialog literalRange(controller, literal);
    literalRange.accept();
    const EntityId array = controller->createVariable(ElementKind::Variable, QPointF(200.0, 0.0));
    controller->setEquation(array, "1, 2");
    controller->setNoiseSeed(7);
    scene->item(literal)->setSelected(true);

    lockAction->trigger();
    QVERIFY(lockAction->isChecked());
    QVERIFY(scene->editingLocked());
    QVERIFY(!(scene->item(literal)->flags() & QGraphicsItem::ItemIsMovable));
    QVERIFY(!window.findChild<QAction *>(QStringLiteral("newAction"))->isEnabled());
    QVERIFY(!window.findChild<QAction *>(QStringLiteral("simulationSettingsAction"))->isEnabled());
    QVERIFY(window.findChild<QAction *>(QStringLiteral("formulaEditorAction"))->isEnabled());
    QVERIFY(!window.findChild<QAction *>(QStringLiteral("displayPropertiesAction"))->isEnabled());
    QVERIFY(!window.findChild<QAction *>(QStringLiteral("undoAction"))->isEnabled());
    const int commandCount = controller->undoStack().count();
    QCOMPARE(scene->createElementAt(ElementKind::Variable, QPointF(600.0, 0.0)), EntityId(0));
    scene->removeSelected();
    QVERIFY(controller->document().find(literal));
    QVERIFY(!scene->renameSelected("changed"));
    QVERIFY(!scene->setSelectedEquation("9"));
    QCOMPARE(controller->undoStack().count(), commandCount);

    QWidget *sliderWidget = parameterEditorWidget(*scene);
    QSlider *slider = sliderWidget ? sliderWidget->findChild<QSlider *>(QStringLiteral("modelParameterSlider")) : nullptr;
    QLabel *minimum = sliderWidget ? sliderWidget->findChild<QLabel *>(QStringLiteral("modelParameterMinimum")) : nullptr;
    QLabel *maximum = sliderWidget ? sliderWidget->findChild<QLabel *>(QStringLiteral("modelParameterMaximum")) : nullptr;
    QLabel *value = sliderWidget ? sliderWidget->findChild<QLabel *>(QStringLiteral("modelParameterValue")) : nullptr;
    QLabel *name = sliderWidget ? sliderWidget->findChild<QLabel *>(QStringLiteral("modelParameterName")) : nullptr;
    QLabel *compactValue = sliderWidget ? sliderWidget->findChild<QLabel *>(QStringLiteral("modelParameterCompactValue")) : nullptr;
    QVERIFY(slider);
    QVERIFY(value);
    QVERIFY(minimum);
    QVERIFY(maximum);
    QVERIFY(name);
    QVERIFY(compactValue);
    QVERIFY(minimum->isVisible());
    QVERIFY(maximum->isVisible());
    QVERIFY(value->isVisible());
    QVERIFY(!name->isVisible());
    QVERIFY(!compactValue->isVisible());
    QVERIFY(slider->isEnabled());
    QCOMPARE(slider->minimumHeight(), 0);
    QCOMPARE(slider->cursor().shape(), Qt::SizeHorCursor);
    QVERIFY(slider->styleSheet().contains(QStringLiteral("width: 24px")));
    QGraphicsProxyWidget *parameterProxy = parameterEditorProxy(*scene);
    QVERIFY(parameterProxy);
    QCOMPARE(parameterProxy->pos().x() + parameterProxy->size().width() / 2.0, scene->item(literal)->pos().x());
    QCOMPARE(parameterProxy->pos().y(), scene->item(literal)->pos().y()
        + scene->item(literal)->shape().boundingRect().bottom() + 4.0);
    const quint64 planRevision = controller->planRevision();
    QVERIFY(controller->setModelParameterValue(literal, 4.0));
    QCOMPARE(controller->document().findByName("rate")->equation(), QStringLiteral("4"));
    QVERIFY(controller->setParameterRange(literal, SimulationRange {0.0, 10.0, 0.5}));
    QCOMPARE(minimum->text(), QStringLiteral("0"));
    QCOMPARE(maximum->text(), QStringLiteral("10"));
    QCOMPARE(value->text(), QStringLiteral("4"));
    const int beforeDrag = controller->undoStack().count();
    const QRect handleBefore = sliderHandleRect(slider);
    const QPoint pressPosition = handleBefore.center();
    QMouseEvent press(QEvent::MouseButtonPress, pressPosition, slider->mapToGlobal(pressPosition),
        Qt::LeftButton, Qt::LeftButton, Qt::NoModifier);
    QApplication::sendEvent(slider, &press);
    QVERIFY(slider->isSliderDown());
    const QPoint movePosition(slider->width() - 2, pressPosition.y());
    QMouseEvent move(QEvent::MouseMove, movePosition, slider->mapToGlobal(movePosition),
        Qt::NoButton, Qt::LeftButton, Qt::NoModifier);
    QApplication::sendEvent(slider, &move);
    QVERIFY(slider->value() > 4000);
    const QRect handleAfter = sliderHandleRect(slider);
    QVERIFY(handleAfter.center().x() > handleBefore.center().x());
    QMouseEvent release(QEvent::MouseButtonRelease, movePosition, slider->mapToGlobal(movePosition),
        Qt::LeftButton, Qt::NoButton, Qt::NoModifier);
    QApplication::sendEvent(slider, &release);
    QVERIFY(!slider->isSliderDown());
    QCOMPARE(controller->document().findByName("rate")->equation(), QStringLiteral("10"));
    QCOMPARE(controller->undoStack().count(), beforeDrag + 1);
    QCOMPARE(controller->planRevision(), planRevision);
    QVERIFY(scene->editingLocked());

    QTemporaryDir directory;
    QVERIFY(directory.isValid());
    const QString path = directory.filePath(QStringLiteral("locked.qds"));
    QVERIFY(window.saveFile(path));
    Document restored;
    qds::io::Workspace workspace;
    QString error;
    QVERIFY2(qds::io::DocumentFile::open(path, restored, workspace, &error), qPrintable(error));
    QCOMPARE(restored.findByName("rate")->equation(), QStringLiteral("10"));
    QVERIFY(restored.findByName("rate")->parameterRange());
    QCOMPARE(*restored.findByName("rate")->parameterRange(), (SimulationRange {0.0, 10.0, 0.5}));

    lockAction->trigger();
    QVERIFY(!scene->editingLocked());
    QVERIFY(scene->item(literal)->flags() & QGraphicsItem::ItemIsMovable);
    QAction *undoAction = window.findChild<QAction *>(QStringLiteral("undoAction"));
    QVERIFY(undoAction && undoAction->isEnabled());
    undoAction->trigger();
    QCOMPARE(controller->document().findByName("rate")->equation(), QStringLiteral("4"));
    lockAction->trigger();
    window.findChild<QAction *>(QStringLiteral("graphAction"))->trigger();
    QVERIFY(scene->editingLocked());
    for (int index = 0; index < 10; ++index)
        lockAction->trigger();
    QVERIFY(scene->editingLocked());
    lockAction->trigger();
    QVERIFY(!scene->editingLocked());

    QDockWidget *modelDock = window.findChild<QDockWidget *>(QStringLiteral("modelDock"));
    QVERIFY(modelDock);
    QVERIFY(modelDock->contextMenuPolicy() != Qt::CustomContextMenu);
    QTimer::singleShot(50, &window, []() {
        auto *menu = qobject_cast<QMenu *>(QApplication::activePopupWidget());
        if (!menu)
            return;
        QAction *lock = menu->findChild<QAction *>(QStringLiteral("lockContextAction"));
        menu->close();
        if (lock)
            lock->trigger();
    });
    QGraphicsSceneContextMenuEvent blankContext(QEvent::GraphicsSceneContextMenu);
    blankContext.setScenePos(QPointF(2000.0, 2000.0));
    blankContext.setScreenPos(QPoint(100, 100));
    QApplication::sendEvent(scene, &blankContext);
    QVERIFY(scene->editingLocked());
    QVERIFY(lockAction->isChecked());

    QTimer::singleShot(50, &window, []() {
        auto *menu = qobject_cast<QMenu *>(QApplication::activePopupWidget());
        if (!menu)
            return;
        QAction *formula = menu->findChild<QAction *>(QStringLiteral("formulaEditorAction"));
        QAction *lock = menu->findChild<QAction *>(QStringLiteral("lockContextAction"));
        QVERIFY(formula && formula->isEnabled());
        QVERIFY(lock);
        menu->close();
        if (lock)
            lock->trigger();
    });
    QGraphicsSceneContextMenuEvent context(QEvent::GraphicsSceneContextMenu);
    context.setScenePos(scene->item(literal)->center());
    context.setScreenPos(QPoint(100, 100));
    QApplication::sendEvent(scene, &context);
    QVERIFY(!scene->editingLocked());
    QVERIFY(!lockAction->isChecked());
}

void TestEditor::wfinvModelParameterSliderDrag()
{
    MainWindow window;
    window.show();
    QVERIFY(QTest::qWaitForWindowExposed(&window));
    QVERIFY(window.openFile(QStringLiteral(QDS_WFINV_MDL_PATH)));
    auto *controller = window.findChild<DocumentController *>();
    auto *simulation = window.findChild<SimulationController *>();
    auto *scene = window.findChild<DiagramScene *>();
    auto *view = window.findChild<DiagramView *>();
    QVERIFY(controller && simulation && scene && view);
    const ModelElement *productivity = controller->document().findByName("productivity");
    QVERIFY(productivity);
    const Vec2 importedPosition = controller->document().view(kDefaultViewId).position(productivity->id());
    QCOMPARE(importedPosition, Vec2({480.0, 120.0}));
    const int importCommandCount = controller->undoStack().count();
    QTest::mouseClick(view->viewport(), Qt::LeftButton, Qt::NoModifier,
        view->mapFromScene(scene->item(productivity->id())->center()));
    QCOMPARE(controller->document().view(kDefaultViewId).position(productivity->id()), importedPosition);
    QCOMPARE(scene->item(productivity->id())->pos(), QPointF(480.0, 120.0));
    QCOMPARE(controller->undoStack().count(), importCommandCount);
    scene->item(productivity->id())->setSelected(true);
    QAction *lockAction = window.findChild<QAction *>(QStringLiteral("lockAction"));
    QVERIFY(lockAction);
    lockAction->trigger();
    QVERIFY(scene->editingLocked());
    QWidget *defaultSliderWidget = parameterEditorWidget(*scene);
    QVERIFY(defaultSliderWidget && defaultSliderWidget->isVisible());
    auto *defaultMinimum = defaultSliderWidget->findChild<QLabel *>(QStringLiteral("modelParameterMinimum"));
    auto *defaultMaximum = defaultSliderWidget->findChild<QLabel *>(QStringLiteral("modelParameterMaximum"));
    QVERIFY(defaultMinimum && defaultMaximum);
    QCOMPARE(defaultMinimum->text(), QStringLiteral("0"));
    QCOMPARE(defaultMaximum->text(), QStringLiteral("2"));
    QVERIFY(productivity->parameterRange());
    QCOMPARE(*productivity->parameterRange(), (SimulationRange {0.0, 2.0, 0.01}));
    const ModelElement *coverage = controller->document().findByName("inventory coverage");
    QVERIFY(coverage);
    scene->clearSelection();
    scene->item(coverage->id())->setSelected(true);
    QCOMPARE(defaultMinimum->text(), QStringLiteral("0"));
    QCOMPARE(defaultMaximum->text(), QStringLiteral("6"));
    QVERIFY(coverage->parameterRange());
    QCOMPARE(*coverage->parameterRange(), (SimulationRange {0.0, 6.0, 0.03}));
    scene->clearSelection();
    scene->item(productivity->id())->setSelected(true);
    QCOMPARE(defaultMaximum->text(), QStringLiteral("2"));
    QVERIFY(simulation->start(QStringLiteral("base")));
    QTRY_COMPARE(simulation->status(), SimulationSessionStatus::Completed);
    QTRY_VERIFY(!simulation->isBusy());
    QVERIFY(scene->editingLocked());
    scene->item(productivity->id())->setSelected(true);
    QWidget *sliderWidget = parameterEditorWidget(*scene);
    QSlider *slider = sliderWidget ? sliderWidget->findChild<QSlider *>(QStringLiteral("modelParameterSlider")) : nullptr;
    QLabel *minimum = sliderWidget ? sliderWidget->findChild<QLabel *>(QStringLiteral("modelParameterMinimum")) : nullptr;
    QLabel *maximum = sliderWidget ? sliderWidget->findChild<QLabel *>(QStringLiteral("modelParameterMaximum")) : nullptr;
    QLabel *value = sliderWidget ? sliderWidget->findChild<QLabel *>(QStringLiteral("modelParameterValue")) : nullptr;
    QVERIFY(slider && minimum && maximum && value);
    QVERIFY(sliderWidget->isVisible());
    QVERIFY(slider->isVisible());
    QCOMPARE(minimum->text(), QStringLiteral("0"));
    QCOMPARE(maximum->text(), QStringLiteral("2"));
    const quint64 planRevision = controller->planRevision();
    const int commandCount = controller->undoStack().count();
    const QRect handleBefore = sliderHandleRect(slider);
    const QPoint pressPosition = handleBefore.center();
    QMouseEvent press(QEvent::MouseButtonPress, pressPosition, slider->mapToGlobal(pressPosition),
        Qt::LeftButton, Qt::LeftButton, Qt::NoModifier);
    QApplication::sendEvent(slider, &press);
    QVERIFY(slider->isSliderDown());
    const QPoint movePosition(slider->width() - 2, pressPosition.y());
    QMouseEvent move(QEvent::MouseMove, movePosition, slider->mapToGlobal(movePosition),
        Qt::NoButton, Qt::LeftButton, Qt::NoModifier);
    QApplication::sendEvent(slider, &move);
    const QRect handleAfter = sliderHandleRect(slider);
    QVERIFY(handleAfter.center().x() > handleBefore.center().x());
    QCOMPARE(minimum->text(), QStringLiteral("0"));
    QCOMPARE(maximum->text(), QStringLiteral("2"));
    QMouseEvent release(QEvent::MouseButtonRelease, movePosition, slider->mapToGlobal(movePosition),
        Qt::LeftButton, Qt::NoButton, Qt::NoModifier);
    QApplication::sendEvent(slider, &release);
    QCOMPARE(controller->document().findByName("productivity")->equation(), QStringLiteral("2"));
    QVERIFY(controller->document().findByName("productivity")->parameterRange());
    QCOMPARE(*controller->document().findByName("productivity")->parameterRange(),
        (SimulationRange {0.0, 2.0, 0.01}));
    QCOMPARE(value->text(), QStringLiteral("2"));
    QCOMPARE(controller->undoStack().count(), commandCount + 1);
    QCOMPARE(controller->planRevision(), planRevision);
    scene->clearSelection();
    scene->item(coverage->id())->setSelected(true);
    QCOMPARE(minimum->text(), QStringLiteral("0"));
    QCOMPARE(maximum->text(), QStringLiteral("6"));
    scene->clearSelection();
    scene->item(productivity->id())->setSelected(true);
    QCOMPARE(minimum->text(), QStringLiteral("0"));
    QCOMPARE(maximum->text(), QStringLiteral("2"));
}

void TestEditor::lockDuringSimulation()
{
    MainWindow window;
    auto *controller = window.findChild<DocumentController *>();
    auto *simulation = window.findChild<SimulationController *>();
    auto *scene = window.findChild<DiagramScene *>();
    auto *lockAction = window.findChild<QAction *>(QStringLiteral("lockAction"));
    QVERIFY(controller && simulation && scene && lockAction);
    const EntityId rate = controller->createVariable(ElementKind::Variable, QPointF());
    controller->renameElement(rate, "rate");
    controller->setEquation(rate, "3");
    QVERIFY(controller->setModelParameter(rate, true));
    const EntityId output = controller->createVariable(ElementKind::Variable, QPointF(200.0, 0.0));
    controller->renameElement(output, "output");
    controller->setEquation(output, "rate * 2");
    QVERIFY(controller->setSimulationSettings({0.0, 10000000.0, 1.0, 1.0}));
    auto *runName = window.findChild<QComboBox *>(QStringLiteral("runNameCombo"));
    runName->setCurrentText(QStringLiteral("long"));
    window.findChild<QAction *>(QStringLiteral("runAction"))->trigger();
    QTRY_VERIFY(simulation->isBusy());
    QTest::qWait(20);
    QVERIFY(scene->editingLocked());
    QVERIFY(lockAction->isChecked());
    QVERIFY(!lockAction->isEnabled());
    lockAction->setChecked(false);
    QVERIFY(lockAction->isChecked());

    scene->item(rate)->setSelected(true);
    QWidget *sliderWidget = parameterEditorWidget(*scene);
    QSlider *slider = sliderWidget ? sliderWidget->findChild<QSlider *>(QStringLiteral("modelParameterSlider")) : nullptr;
    QVERIFY(slider && slider->isEnabled());
    QVERIFY(controller->setParameterRange(rate, SimulationRange {0.0, 10.0, 0.5}));
    slider->setValue(8000);
    QCOMPARE(controller->document().findByName("rate")->equation(), QStringLiteral("8"));
    window.findChild<QAction *>(QStringLiteral("cancelAction"))->trigger();
    QTRY_COMPARE(simulation->status(), SimulationSessionStatus::Cancelled);
    QTRY_VERIFY(!simulation->isBusy());
    QVERIFY(scene->editingLocked());
    QVERIFY(lockAction->isEnabled());
    QVERIFY(simulation->lastRun());
    const QVector<double> activeValues = simulation->lastRun()->series("output");
    QVERIFY(!activeValues.isEmpty());
    for (const double sample : activeValues)
        QCOMPARE(sample, 6.0);

    QVERIFY(controller->setSimulationSettings({0.0, 2.0, 1.0, 1.0}));
    runName->setCurrentText(QStringLiteral("next"));
    window.findChild<QAction *>(QStringLiteral("runAction"))->trigger();
    QTRY_COMPARE(simulation->status(), SimulationSessionStatus::Completed);
    QTRY_VERIFY(!simulation->isBusy());
    QCOMPARE(simulation->lastRun()->series("output"), (QVector<double> {16.0, 16.0, 16.0}));
    QCOMPARE(activeValues, QVector<double>(activeValues.size(), 6.0));
    QVERIFY(scene->editingLocked());
    lockAction->trigger();
    QVERIFY(!scene->editingLocked());
}

void TestEditor::stockDiagnosticPresentation()
{
    MainWindow window;
    window.resize(1000, 800);
    window.show();
    QVERIFY(QTest::qWaitForWindowExposed(&window));
    auto *controller = window.findChild<DocumentController *>();
    auto *simulation = window.findChild<SimulationController *>();
    const EntityId variable = controller->createVariable(ElementKind::Variable, QPointF());
    controller->renameElement(variable, "Variable1");
    controller->setEquation(variable, "144");
    const EntityId stock = controller->createVariable(ElementKind::Stock, QPointF(0.0, 100.0));
    controller->renameElement(stock, "Stock1");
    const EntityId cloud = controller->createCloud(QPointF(-200.0, 100.0));
    const EntityId flow = controller->createFlow(cloud, stock);
    controller->setEquation(flow, "Variable1*Stock1");
    auto *issuesDock = window.findChild<QDockWidget *>(QStringLiteral("issuesDock"));
    QVERIFY(issuesDock);
    issuesDock->hide();
    simulation->start("invalid");
    QCOMPARE(simulation->status(), SimulationSessionStatus::Failed);
    QVERIFY(!issuesDock->isHidden());
    auto *issues = issuesDock->findChild<QListWidget *>();
    QVERIFY(issues && issues->count() == 1);
    QCOMPARE(issues->item(0)->text(), QStringLiteral("[Error] Stock1: Stock has no initial value formula."));
    QCOMPARE(issues->item(0)->data(Qt::UserRole).toULongLong(), static_cast<qulonglong>(stock));

    auto *resultsDock = window.findChild<QDockWidget *>(QStringLiteral("layerDock"));
    QVERIFY(resultsDock);
    window.tabifyDockWidget(issuesDock, resultsDock);
    issuesDock->show();
    resultsDock->show();
    resultsDock->raise();
    QApplication::processEvents();
    simulation->start("invalid-again");
    QTabBar *tabs = nullptr;
    for (QTabBar *candidate : window.findChildren<QTabBar *>()) {
        if (candidate->objectName() == QStringLiteral("viewTabBar") || !candidate->isVisible())
            continue;
        for (int index = 0; index < candidate->count(); ++index) {
            if (candidate->tabText(index) == QStringLiteral("Model validation"))
                tabs = candidate;
        }
    }
    QVERIFY(tabs);
    QCOMPARE(tabs->tabText(tabs->currentIndex()), QStringLiteral("Model validation"));
}

void TestEditor::diagramConsistencyPresentation()
{
    MainWindow window;
    auto *controller = window.findChild<DocumentController *>();
    auto *scene = window.findChild<DiagramScene *>();
    QVERIFY(controller && scene);
    const EntityId source = controller->createVariable(ElementKind::Variable, QPointF());
    const EntityId target = controller->createVariable(ElementKind::Variable, QPointF(240.0, 0.0));
    const EntityId other = controller->createVariable(ElementKind::Variable, QPointF(-240.0, 0.0));
    QVERIFY(controller->renameElement(source, "Source"));
    QVERIFY(controller->renameElement(target, "Target"));
    QVERIFY(controller->renameElement(other, "Other"));
    controller->setEquation(source, "1");
    controller->setEquation(target, "Source");
    controller->setEquation(other, "1");
    controller->createConnector(other, target);
    const SimulationCompileResult compiled = compileSimulation(controller->document());
    QVERIFY(compiled.plan);

    QAction *check = window.findChild<QAction *>(QStringLiteral("checkModelAction"));
    auto *dock = window.findChild<QDockWidget *>(QStringLiteral("issuesDock"));
    QVERIFY(check && dock);
    check->trigger();
    auto *list = dock->findChild<QListWidget *>();
    QVERIFY(list);
    bool warningFound = false;
    QListWidgetItem *noteItem = nullptr;
    for (int index = 0; index < list->count(); ++index) {
        QListWidgetItem *item = list->item(index);
        const QString text = item->text();
        if (text.contains(QStringLiteral("[Warning]")) && text.contains(QStringLiteral("Other"))
            && text.contains(QStringLiteral("Target")))
            warningFound = true;
        if (text.contains(QStringLiteral("[Note]")) && text.contains(QStringLiteral("Source"))
            && text.contains(QStringLiteral("Target")))
            noteItem = item;
    }
    QVERIFY(warningFound);
    QVERIFY(noteItem);
    emit list->itemDoubleClicked(noteItem);
    QCOMPARE(scene->selectedElementIds(), QVector<EntityId> {target});
}

void TestEditor::unitsCheckPresentation()
{
    MainWindow window;
    auto *controller = window.findChild<DocumentController *>();
    auto *scene = window.findChild<DiagramScene *>();
    auto *action = window.findChild<QAction *>(QStringLiteral("unitsCheckAction"));
    auto *dock = window.findChild<QDockWidget *>(QStringLiteral("issuesDock"));
    QVERIFY(controller && scene && action && dock);
    QVERIFY(action->isEnabled());
    const EntityId base = controller->createVariable(ElementKind::Variable, QPointF());
    const EntityId mismatch = controller->createVariable(ElementKind::Variable, QPointF(240.0, 0.0));
    controller->renameElement(base, "base");
    controller->setUnit(base, "kg*m/s^2");
    controller->setEquation(base, "1");
    controller->renameElement(mismatch, "mismatch");
    controller->setUnit(mismatch, "kg");
    controller->setEquation(mismatch, "base + base");
    action->trigger();
    auto *list = dock->findChild<QListWidget *>();
    QVERIFY(list && !dock->isHidden());
    bool found = false;
    QListWidgetItem *foundItem = nullptr;
    for (int index = 0; index < list->count(); ++index) {
        if (list->item(index)->text().contains(QStringLiteral("Unit mismatch"))) {
            found = true;
            foundItem = list->item(index);
        }
    }
    QVERIFY(found && foundItem);
    emit list->itemDoubleClicked(foundItem);
    QCOMPARE(scene->selectedElementIds(), QVector<EntityId> {mismatch});
    const SimulationCompileResult compiled = compileSimulation(controller->document());
    QVERIFY(compiled.plan);
}

void TestEditor::validationEmptyFeedback()
{
    MainWindow window;
    auto *checkModel = window.findChild<QAction *>(QStringLiteral("checkModelAction"));
    auto *unitsCheck = window.findChild<QAction *>(QStringLiteral("unitsCheckAction"));
    auto *dock = window.findChild<QDockWidget *>(QStringLiteral("issuesDock"));
    QVERIFY(checkModel && unitsCheck && dock);
    auto *list = dock->findChild<QListWidget *>();
    QVERIFY(list);

    dock->hide();
    checkModel->trigger();
    QVERIFY(!dock->isHidden());
    QCOMPARE(list->count(), 1);
    QCOMPARE(list->item(0)->text(), QStringLiteral("Model check completed: no issues found."));
    QVERIFY(!(list->item(0)->flags() & Qt::ItemIsSelectable));
    QCOMPARE(window.statusBar()->currentMessage(), QStringLiteral("Model check completed: no issues found."));

    dock->hide();
    unitsCheck->trigger();
    QVERIFY(!dock->isHidden());
    QCOMPARE(list->count(), 1);
    QCOMPARE(list->item(0)->text(), QStringLiteral("Units check completed: no issues found."));
    QVERIFY(!(list->item(0)->flags() & Qt::ItemIsSelectable));
    QCOMPARE(window.statusBar()->currentMessage(), QStringLiteral("Units check completed: no issues found."));
}

void TestEditor::causalAnalysisDialog()
{
    MainWindow window;
    auto *controller = window.findChild<DocumentController *>();
    auto *scene = window.findChild<DiagramScene *>();
    QVERIFY(controller && scene);
    const EntityId a = controller->createVariable(ElementKind::Variable, QPointF());
    const EntityId b = controller->createVariable(ElementKind::Variable, QPointF(200.0, 0.0));
    const EntityId c = controller->createVariable(ElementKind::Variable, QPointF(0.0, 200.0));
    const EntityId d = controller->createVariable(ElementKind::Variable, QPointF(200.0, 200.0));
    const EntityId e = controller->createVariable(ElementKind::Variable, QPointF(400.0, 200.0));
    controller->setEquation(a, "1");
    controller->setEquation(b, "Variable1");
    controller->setEquation(c, "Variable1");
    controller->setEquation(d, "Variable2 + Variable3");
    controller->setEquation(e, "Variable4");
    auto *causesAction = window.findChild<QAction *>(QStringLiteral("causesTreeAction"));
    auto *usesAction = window.findChild<QAction *>(QStringLiteral("usesTreeAction"));
    auto *chainAction = window.findChild<QAction *>(QStringLiteral("causalChainAction"));
    QVERIFY(causesAction && usesAction && chainAction);
    QVERIFY(!causesAction->isEnabled());
    QVERIFY(!usesAction->isEnabled());
    QVERIFY(chainAction->isEnabled());
    scene->item(d)->setSelected(true);
    QVERIFY(causesAction->isEnabled());
    QVERIFY(usesAction->isEnabled());

    const auto nodeCount = [](QGraphicsScene *graph) {
        int count = 0;
        for (QGraphicsItem *item : graph->items())
            count += item->data(1).toString() == QStringLiteral("causalNode") ? 1 : 0;
        return count;
    };
    causesAction->trigger();
    QPointer<CausalAnalysisDialog> causesDialog = window.findChild<CausalAnalysisDialog *>();
    QVERIFY(causesDialog);
    auto *graph = causesDialog->findChild<QGraphicsScene *>(QStringLiteral("causalGraphScene"));
    auto *graphView = causesDialog->findChild<CausalGraphView *>(QStringLiteral("causalGraphView"));
    auto *causesDepth = causesDialog->findChild<QSpinBox *>(QStringLiteral("causesDepth"));
    auto *usesDepth = causesDialog->findChild<QSpinBox *>(QStringLiteral("usesDepth"));
    QVERIFY(graph && graphView && causesDepth && usesDepth);
    QCOMPARE(causesDepth->value(), 2);
    QCOMPARE(usesDepth->value(), 0);
    QCOMPARE(nodeCount(graph), 5);
    QVERIFY(graphView->fitToWindowEnabled());
    auto *fitCheck = causesDialog->findChild<QCheckBox *>(QStringLiteral("fitGraphCheckBox"));
    QVERIFY(fitCheck && fitCheck->isChecked());
    int arrowHeads = 0;
    for (QGraphicsItem *item : graph->items()) {
        if (auto *rect = dynamic_cast<QGraphicsRectItem *>(item))
            QCOMPARE(rect->pen().style(), Qt::NoPen);
        if (item->type() == QGraphicsPolygonItem::Type)
            ++arrowHeads;
    }
    QCOMPARE(arrowHeads, 4);
    QGraphicsItem *sourceNode = nullptr;
    for (QGraphicsItem *item : graph->items()) {
        if (item->data(1).toString() == QStringLiteral("causalNode") && item->data(0).toULongLong() == a)
            sourceNode = item;
    }
    QVERIFY(sourceNode);
    QVERIFY(sourceNode->pos().x() < 0.0);
    QCOMPARE(dynamic_cast<QGraphicsRectItem *>(sourceNode)->rect().width(),
        QFontMetricsF(causesDialog->font()).horizontalAdvance("Variable1") + 12.0);
    QGraphicsSceneMouseEvent doubleClick(QEvent::GraphicsSceneMouseDoubleClick);
    doubleClick.setButton(Qt::LeftButton);
    doubleClick.setButtons(Qt::LeftButton);
    doubleClick.setScenePos(sourceNode->pos());
    QApplication::sendEvent(graph, &doubleClick);
    QCOMPARE(scene->selectedElementIds(), QVector<EntityId> {a});

    causesDialog->copyGraph();
    QVERIFY(!QApplication::clipboard()->image().isNull());
    QTemporaryDir directory;
    QVERIFY(directory.isValid());
    const QString graphPath = directory.filePath(QStringLiteral("causes.png"));
    QVERIFY(causesDialog->saveGraph(graphPath));
    QVERIFY(!QImage(graphPath).isNull());
    QWheelEvent zoom(graphView->viewport()->rect().center(), graphView->viewport()->mapToGlobal(QPoint(10, 10)),
        QPoint(), QPoint(0, 120), Qt::NoButton, Qt::NoModifier, Qt::NoScrollPhase, false);
    QApplication::sendEvent(graphView->viewport(), &zoom);
    QVERIFY(!graphView->fitToWindowEnabled());
    causesDialog->fitGraph();
    QVERIFY(graphView->fitToWindowEnabled());

    usesAction->trigger();
    QTRY_VERIFY(!causesDialog);
    QPointer<CausalAnalysisDialog> usesDialog = window.findChild<CausalAnalysisDialog *>();
    QVERIFY(usesDialog);
    graph = usesDialog->findChild<QGraphicsScene *>(QStringLiteral("causalGraphScene"));
    causesDepth = usesDialog->findChild<QSpinBox *>(QStringLiteral("causesDepth"));
    usesDepth = usesDialog->findChild<QSpinBox *>(QStringLiteral("usesDepth"));
    QVERIFY(graph && causesDepth && usesDepth);
    QCOMPARE(causesDepth->value(), 0);
    QCOMPARE(usesDepth->value(), 2);
    QCOMPARE(nodeCount(graph), 5);
    usesDepth->setValue(1);
    QCOMPARE(nodeCount(graph), 3);

    chainAction->trigger();
    QVERIFY(usesDialog);
    QPointer<CausalChainDialog> chainDialog = window.findChild<CausalChainDialog *>();
    QVERIFY(chainDialog);
    auto *source = chainDialog->findChild<QComboBox *>(QStringLiteral("chainSource"));
    auto *target = chainDialog->findChild<QComboBox *>(QStringLiteral("chainTarget"));
    auto *chain = chainDialog->findChild<QTreeWidget *>(QStringLiteral("chainList"));
    auto *empty = chainDialog->findChild<QLabel *>(QStringLiteral("emptyChainLabel"));
    QVERIFY(source && target && chain && empty);
    source->setCurrentIndex(source->findData(static_cast<qulonglong>(a)));
    target->setCurrentIndex(target->findData(static_cast<qulonglong>(e)));
    QCOMPARE(chain->topLevelItemCount(), 2);
    QTreeWidgetItem *firstChain = chain->topLevelItem(0);
    QCOMPARE(firstChain->childCount(), 4);
    QCOMPARE(firstChain->child(0)->data(1, Qt::UserRole).toULongLong(), a);
    QCOMPARE(firstChain->child(1)->data(1, Qt::UserRole).toULongLong(), b);
    QCOMPARE(firstChain->child(2)->data(1, Qt::UserRole).toULongLong(), d);
    QCOMPARE(firstChain->child(3)->data(1, Qt::UserRole).toULongLong(), e);
    auto *chainLimit = chainDialog->findChild<QSpinBox *>(QStringLiteral("chainLimit"));
    QVERIFY(chainLimit);
    chainLimit->setValue(1);
    QCOMPARE(chain->topLevelItemCount(), 1);
    chainLimit->setValue(50);
    QCOMPARE(chain->topLevelItemCount(), 2);
    source->setCurrentIndex(source->findData(static_cast<qulonglong>(e)));
    target->setCurrentIndex(target->findData(static_cast<qulonglong>(a)));
    QCOMPARE(chain->topLevelItemCount(), 0);
    QVERIFY(!empty->isHidden());
    controller->replaceDocument(Document {});
    QTRY_VERIFY(!usesDialog);
    QTRY_VERIFY(!chainDialog);

    auto *shortLivedController = new DocumentController;
    auto *shortLivedDialog = new CausalChainDialog(shortLivedController, 0);
    delete shortLivedController;
    delete shortLivedDialog;

    MainWindow wfinvWindow;
    QVERIFY(wfinvWindow.openFile(QStringLiteral(QDS_WFINV_MDL_PATH)));
    auto *wfinvController = wfinvWindow.findChild<DocumentController *>();
    auto *wfinvScene = wfinvWindow.findChild<DiagramScene *>();
    const ModelElement *inventory = wfinvController->document().findByName("Inventory");
    QVERIFY(inventory);
    wfinvScene->item(inventory->id())->setSelected(true);
    wfinvWindow.findChild<QAction *>(QStringLiteral("causesTreeAction"))->trigger();
    auto *wfinvDialog = wfinvWindow.findChild<CausalAnalysisDialog *>();
    auto *wfinvGraph = wfinvDialog->findChild<QGraphicsScene *>(QStringLiteral("causalGraphScene"));
    QVERIFY(wfinvGraph);
    const ModelElement *production = wfinvController->document().findByName("production");
    const ModelElement *sales = wfinvController->document().findByName("sales");
    QVERIFY(production && sales);
    bool hasProduction = false;
    bool hasSales = false;
    for (QGraphicsItem *item : wfinvGraph->items()) {
        hasProduction = hasProduction || item->data(0).toULongLong() == production->id();
        hasSales = hasSales || item->data(0).toULongLong() == sales->id();
    }
    QVERIFY(hasProduction);
    QVERIFY(hasSales);

    wfinvWindow.findChild<QAction *>(QStringLiteral("causalChainAction"))->trigger();
    auto *wfinvChainDialog = wfinvWindow.findChild<CausalChainDialog *>();
    QVERIFY(wfinvChainDialog);
    QVERIFY(wfinvChainDialog->findChild<QHBoxLayout *>(QStringLiteral("chainEndpoints")));
    auto *chainSource = wfinvChainDialog->findChild<QComboBox *>(QStringLiteral("chainSource"));
    auto *chainTarget = wfinvChainDialog->findChild<QComboBox *>(QStringLiteral("chainTarget"));
    auto *wfinvChain = wfinvChainDialog->findChild<QTreeWidget *>(QStringLiteral("chainList"));
    const ModelElement *productivity = wfinvController->document().findByName("productivity");
    chainSource->setCurrentIndex(chainSource->findData(static_cast<qulonglong>(productivity->id())));
    chainTarget->setCurrentIndex(chainTarget->findData(static_cast<qulonglong>(inventory->id())));
    QCOMPARE(wfinvChain->topLevelItemCount(), 2);
    QTreeWidgetItem *shortest = wfinvChain->topLevelItem(0);
    QCOMPARE(shortest->childCount(), 3);
    QCOMPARE(shortest->child(0)->data(1, Qt::UserRole).toULongLong(), productivity->id());
    QCOMPARE(shortest->child(1)->data(1, Qt::UserRole).toULongLong(), production->id());
    QCOMPARE(shortest->child(2)->data(1, Qt::UserRole).toULongLong(), inventory->id());
    QTreeWidgetItem *longer = wfinvChain->topLevelItem(1);
    QCOMPARE(longer->childCount(), 6);
    QCOMPARE(longer->child(1)->data(1, Qt::UserRole).toULongLong(),
        wfinvController->document().findByName("target workforce")->id());
    QCOMPARE(longer->child(2)->data(1, Qt::UserRole).toULongLong(),
        wfinvController->document().findByName("net hire rate")->id());
    QCOMPARE(longer->child(3)->data(1, Qt::UserRole).toULongLong(),
        wfinvController->document().findByName("Workforce")->id());
    QCOMPARE(longer->child(4)->data(1, Qt::UserRole).toULongLong(), production->id());
}

void TestEditor::loopAnalysisDialog()
{
    DocumentController controller;
    const EntityId a = controller.createVariable(ElementKind::Variable, QPointF(0.0, 0.0));
    const EntityId b = controller.createVariable(ElementKind::Variable, QPointF(200.0, 0.0));
    const EntityId c = controller.createVariable(ElementKind::Variable, QPointF(0.0, 200.0));
    const EntityId d = controller.createVariable(ElementKind::Variable, QPointF(200.0, 200.0));
    controller.renameElement(a, "A");
    controller.renameElement(b, "B");
    controller.renameElement(c, "C");
    controller.renameElement(d, "D");
    controller.setEquation(a, "-B");
    controller.setEquation(b, "A");
    controller.setEquation(c, "D");
    controller.setEquation(d, "C");
    controller.createConnector(a, b, ConnectorPolarity::Positive);
    controller.createConnector(b, a, ConnectorPolarity::Positive);
    controller.createConnector(c, d, ConnectorPolarity::Positive);
    controller.createConnector(d, c, ConnectorPolarity::Positive);

    LoopAnalysisDialog dialog(&controller, a);
    auto *source = dialog.findChild<QComboBox *>(QStringLiteral("loopSource"));
    auto *scope = dialog.findChild<QComboBox *>(QStringLiteral("loopScope"));
    auto *limit = dialog.findChild<QSpinBox *>(QStringLiteral("loopLimit"));
    auto *list = dialog.findChild<QTreeWidget *>(QStringLiteral("loopList"));
    auto *status = dialog.findChild<QLabel *>(QStringLiteral("loopStatusLabel"));
    QVERIFY(source && scope && limit && list && status);
    QCOMPARE(source->count(), 2);
    QCOMPARE(source->currentData().toInt(), static_cast<int>(LoopAnalysisSource::Equations));
    QCOMPARE(scope->count(), 2);
    QCOMPARE(scope->currentData().toULongLong(), static_cast<qulonglong>(a));
    QCOMPARE(list->topLevelItemCount(), 1);
    QTreeWidgetItem *loop = list->topLevelItem(0);
    QCOMPARE(loop->text(0), QStringLiteral("Balancing"));
    QVERIFY(loop->text(1).contains(QStringLiteral("A")));
    QVERIFY(loop->text(1).contains(QStringLiteral("B")));
    QCOMPARE(loop->childCount(), 2);
    QCOMPARE(loop->child(0)->text(0), QStringLiteral("+"));
    QCOMPARE(loop->child(1)->text(0), QStringLiteral("-"));
    QVector<LoopLink> highlighted;
    connect(&dialog, &LoopAnalysisDialog::highlightRequested, &dialog,
        [&highlighted](const QVector<LoopLink> &links) { highlighted = links; });
    emit list->itemDoubleClicked(loop->child(0), 1);
    QCOMPARE(highlighted.size(), 1);
    QCOMPARE(highlighted.front().source, a);
    QCOMPARE(highlighted.front().target, b);
    emit list->itemDoubleClicked(loop, 0);
    QCOMPARE(highlighted.size(), 2);

    source->setCurrentIndex(source->findData(static_cast<int>(LoopAnalysisSource::Sketch)));
    QCOMPARE(list->topLevelItemCount(), 1);
    QCOMPARE(list->topLevelItem(0)->text(0), QStringLiteral("Reinforcing"));
    source->setCurrentIndex(source->findData(static_cast<int>(LoopAnalysisSource::Equations)));
    QCOMPARE(list->topLevelItem(0)->text(0), QStringLiteral("Balancing"));
    scope->setCurrentIndex(0);
    QCOMPARE(list->topLevelItemCount(), 2);
    const QStringList loopTypes {list->topLevelItem(0)->text(0), list->topLevelItem(1)->text(0)};
    QVERIFY(loopTypes.contains(QStringLiteral("Balancing")));
    QVERIFY(loopTypes.contains(QStringLiteral("Reinforcing")));
    limit->setValue(1);
    QCOMPARE(list->topLevelItemCount(), 1);
    QVERIFY(!status->isHidden());
    QVERIFY(status->text().contains(QStringLiteral("Result limit reached")));
    limit->setValue(50);
    QCOMPARE(list->topLevelItemCount(), 2);
    const EntityId e = controller.createVariable(ElementKind::Variable, QPointF());
    controller.renameElement(e, "E");
    controller.setEquation(e, "ABS(E)");
    QCOMPARE(list->topLevelItemCount(), 2);
    dialog.findChild<QPushButton *>(QStringLiteral("loopRefresh"))->click();
    QCOMPARE(list->topLevelItemCount(), 3);
    bool unknownFound = false;
    for (int index = 0; index < list->topLevelItemCount(); ++index)
        unknownFound = unknownFound || list->topLevelItem(index)->text(0) == QStringLiteral("Unknown");
    QVERIFY(unknownFound);

    DocumentController emptyController;
    LoopAnalysisDialog empty(&emptyController, 0);
    auto *emptySource = empty.findChild<QComboBox *>(QStringLiteral("loopSource"));
    QVERIFY(emptySource);
    QCOMPARE(emptySource->currentData().toInt(), static_cast<int>(LoopAnalysisSource::Sketch));
    QVERIFY(!empty.findChild<QLabel *>(QStringLiteral("loopStatusLabel"))->isHidden());
    QCOMPARE(empty.findChild<QLabel *>(QStringLiteral("loopStatusLabel"))->text(), QStringLiteral("No loops found in the sketch."));
    emptySource->setCurrentIndex(emptySource->findData(static_cast<int>(LoopAnalysisSource::Equations)));
    QCOMPARE(empty.findChild<QLabel *>(QStringLiteral("loopStatusLabel"))->text(), QStringLiteral("No loops found in the equations."));

    MainWindow window;
    auto *windowController = window.findChild<DocumentController *>();
    auto *scene = window.findChild<DiagramScene *>();
    auto *action = window.findChild<QAction *>(QStringLiteral("loopAnalysisAction"));
    QVERIFY(windowController && scene && action);
    const EntityId first = windowController->createVariable(ElementKind::Variable, QPointF(0.0, 0.0));
    const EntityId second = windowController->createVariable(ElementKind::Variable, QPointF(240.0, 0.0));
    windowController->setEquation(first, "Variable2");
    windowController->setEquation(second, "Variable1");
    const EntityId forward = windowController->createConnector(first, second, ConnectorPolarity::Positive);
    const EntityId backward = windowController->createConnector(second, first, ConnectorPolarity::Positive);
    QVERIFY(action->isEnabled());
    scene->item(first)->setSelected(true);
    action->trigger();
    auto *windowDialog = window.findChild<LoopAnalysisDialog *>();
    QVERIFY(windowDialog);
    auto *windowList = windowDialog->findChild<QTreeWidget *>(QStringLiteral("loopList"));
    QVERIFY(windowList && windowList->topLevelItemCount() == 1);
    const QImage beforeHighlight = scene->renderImage();
    emit windowList->itemDoubleClicked(windowList->topLevelItem(0), 0);
    QVERIFY(scene->linkHighlightCount() > 0);
    QCOMPARE(scene->renderImage(), beforeHighlight);
    QVector<EntityId> selected = scene->selectedElementIds();
    QVERIFY(selected.contains(first));
    QVERIFY(!selected.contains(second));

    ModelLoop fullLoop;
    fullLoop.path = {first, second};
    fullLoop.links = {{first, second, LoopPolarity::Positive}, {second, first, LoopPolarity::Positive}};
    QTimer::singleShot(0, windowDialog, []() {
        auto *menu = qobject_cast<QMenu *>(QApplication::activePopupWidget());
        if (!menu)
            return;
        for (QAction *candidate : menu->actions()) {
            if (candidate->text() == QStringLiteral("Select Loop in Canvas"))
                candidate->trigger();
        }
    });
    emit windowList->customContextMenuRequested(windowList->visualItemRect(windowList->topLevelItem(0)).center());
    QApplication::processEvents();
    QString message;
    QVERIFY(scene->selectLoop(fullLoop, &message));
    selected = scene->selectedElementIds();
    QCOMPARE(selected.size(), 4);
    QVERIFY(!windowDialog->findChild<QLabel *>(QStringLiteral("loopCanvasStatusLabel"))->text().isEmpty());
    QVERIFY(selected.contains(first) && selected.contains(second));
    QVERIFY(selected.contains(forward) && selected.contains(backward));
    QVERIFY(scene->canSelectLoopLink(fullLoop.links.front()));
    QVERIFY(scene->selectLoopLink(fullLoop.links.front(), &message));
    selected = scene->selectedElementIds();
    QCOMPARE(selected.size(), 3);
    QVERIFY(selected.contains(first) && selected.contains(second) && selected.contains(forward));

    const LayerId hiddenLayer = windowController->createLayer(QStringLiteral("Hidden"));
    windowController->setElementsLayer({second}, hiddenLayer);
    windowController->setLayerState(hiddenLayer, false, false, false);
    QVERIFY(!scene->canSelectLoopLink(fullLoop.links.front()));
    QVERIFY(scene->highlightCausalLinks(fullLoop.links).contains(QStringLiteral("Highlighting")));
    QVERIFY(scene->selectLoop(fullLoop, &message));
    QCOMPARE(scene->selectedElementIds(), QVector<EntityId> {first});
    windowController->removeElements({forward, backward});
    QVERIFY(!scene->canSelectLoopLink(fullLoop.links.front()));
    scene->highlightCausalLinks(fullLoop.links);
    for (const ViewElement *element : windowController->document().view(kDefaultViewId).elements())
        QVERIFY(element->kind() != ElementKind::Connector);
    windowController->replaceDocument(Document());
    QApplication::processEvents();
    QCoreApplication::sendPostedEvents(nullptr, QEvent::DeferredDelete);
    QVERIFY(!window.findChild<LoopAnalysisDialog *>());
    QCOMPARE(scene->linkHighlightCount(), 0);
}

void TestEditor::resultsWithoutRunsAndIndependentSelection()
{
    MainWindow window;
    auto *document = window.findChild<DocumentController *>();
    auto *simulation = window.findChild<SimulationController *>();
    auto *scene = window.findChild<DiagramScene *>();
    const EntityId stock = document->createVariable(ElementKind::Stock, QPointF());
    document->renameElement(stock, QStringLiteral("Population"));
    document->setInitialEquation(stock, QStringLiteral("100"));
    const EntityId output = document->createVariable(ElementKind::Variable, QPointF(200.0, 0.0));
    document->renameElement(output, QStringLiteral("output"));
    document->setEquation(output, QStringLiteral("Population * 2"));
    const EntityId constant = document->createVariable(ElementKind::Variable, QPointF(400.0, 0.0));
    document->renameElement(constant, QStringLiteral("constant"));
    document->setEquation(constant, QStringLiteral("2"));
    QVERIFY(simulation->runs().isEmpty());

    auto *dialog = window.findChild<QDialog *>(QStringLiteral("runResultsDialog"));
    auto *variables = window.findChild<QComboBox *>(QStringLiteral("workbenchVariableCombo"));
    QVERIFY(dialog && variables);
    QVERIFY(!window.findChild<QComboBox *>(QStringLiteral("resultsRunCombo")));
    window.findChild<QAction *>(QStringLiteral("graphAction"))->trigger();
    QVERIFY(dialog->isVisible());
    QCOMPARE(dialog->size(), QSize(800, 480));
    QCOMPARE(variables->currentData().toString(), QStringLiteral("population"));
    QVERIFY(variables->findData(QStringLiteral("output")) >= 0);
    QVERIFY(variables->findData(QStringLiteral("constant")) >= 0);
    variables->setCurrentIndex(variables->findData(QStringLiteral("output")));
    QCOMPARE(simulation->workbenchNameKey(), QStringLiteral("output"));
    scene->item(constant)->setSelected(true);
    QApplication::processEvents();
    QCOMPARE(simulation->workbenchNameKey(), QStringLiteral("output"));
    QCOMPARE(variables->currentData().toString(), QStringLiteral("output"));
    window.findChild<QAction *>(QStringLiteral("tableAction"))->trigger();
    QCOMPARE(simulation->workbenchNameKey(), QStringLiteral("output"));

    const EntityId later = document->createVariable(ElementKind::Variable, QPointF(600.0, 0.0));
    document->renameElement(later, QStringLiteral("later"));
    document->setEquation(later, QStringLiteral("output + 1"));
    QTRY_VERIFY(variables->findData(QStringLiteral("later")) >= 0);
    document->replaceDocument(Document());
    QCOMPARE(simulation->workbenchNameKey(), QString());
    QTRY_COMPARE(variables->count(), 0);
    document->createVariable(ElementKind::Stock, QPointF());
    QTRY_COMPARE(variables->count(), 1);
    QCOMPARE(simulation->workbenchNameKey(), QStringLiteral("stock1"));
    QCOMPARE(variables->currentData().toString(), QStringLiteral("stock1"));
}

void TestEditor::resultsDialog()
{
    MainWindow window;
    window.show();
    QVERIFY(QTest::qWaitForWindowExposed(&window));
    auto *controller = window.findChild<DocumentController *>();
    auto *simulation = window.findChild<SimulationController *>();
    auto *scene = window.findChild<DiagramScene *>();
    auto *dock = window.findChild<QDialog *>(QStringLiteral("runResultsDialog"));
    QVERIFY(controller && simulation && scene && dock);
    QVERIFY(!dock->isModal());
    QVERIFY(!dock->testAttribute(Qt::WA_DeleteOnClose));
    QTemporaryDir directory;
    QVERIFY(directory.isValid());
    simulation->configureDocument(directory.filePath(QStringLiteral("results.qds")), false, {});
    QVERIFY(!dock->isVisible());

    const EntityId stock = controller->createVariable(ElementKind::Stock, QPointF());
    const EntityId auxiliary = controller->createVariable(ElementKind::Variable, QPointF(200.0, 0.0));
    controller->renameElement(stock, QStringLiteral("Population"));
    controller->setInitialEquation(stock, QStringLiteral("1000"));
    controller->setUnit(stock, QStringLiteral("rabbit"));
    controller->renameElement(auxiliary, QStringLiteral("birth rate"));
    controller->setEquation(auxiliary, QStringLiteral("Population * 0.125"));
    controller->setUnit(auxiliary, QStringLiteral("fraction/Year"));
    const EntityId constant = controller->createVariable(ElementKind::Variable, QPointF(400.0, 0.0));
    controller->renameElement(constant, QStringLiteral("constant"));
    controller->setEquation(constant, QStringLiteral("5"));
    controller->setSimulationSettings({0.0, 1.0, 1.0, 1.0});
    scene->item(stock)->setSelected(true);
    QCOMPARE(simulation->workbenchVariable(), stock);

    QVERIFY(simulation->start(QStringLiteral("equilib")));
    QTRY_COMPARE(simulation->status(), SimulationSessionStatus::Completed);
    QTRY_VERIFY(!simulation->isBusy());
    QVERIFY(dock->isVisible());
    auto *variables = window.findChild<QComboBox *>(QStringLiteral("workbenchVariableCombo"));
    auto *runs = window.findChild<QComboBox *>(QStringLiteral("resultsRunCombo"));
    auto *datasets = window.findChild<QListWidget *>(QStringLiteral("datasetsList"));
    auto *table = window.findChild<SeriesTable *>(QStringLiteral("resultsTable"));
    auto *tableTitle = window.findChild<QLabel *>(QStringLiteral("resultsTableTitle"));
    auto *status = window.findChild<QLabel *>(QStringLiteral("runStatusLabel"));
    auto *chart = window.findChild<TimeSeriesChartWidget *>();
    auto *tabs = window.findChild<QTabWidget *>();
    QVERIFY(variables && !runs && datasets && table && tableTitle && status && chart && tabs);
    QCOMPARE(table->editTriggers(), QAbstractItemView::NoEditTriggers);
    QVERIFY(!table->automaticRowGrowth());
    QVERIFY(variables->isEditable());
    QCOMPARE(variables->completer()->filterMode(), Qt::MatchContains);
    variables->completer()->setCompletionPrefix(QStringLiteral("birth"));
    QCOMPARE(variables->completer()->completionCount(), 1);
    variables->setCurrentText(QStringLiteral("not a variable"));
    QCOMPARE(simulation->workbenchVariable(), stock);
    variables->setCurrentIndex(variables->findData(QStringLiteral("population")));
    QCOMPARE(tabs->currentWidget(), chart);
    dock->close();
    QVERIFY(!dock->isVisible());
    window.findChild<QAction *>(QStringLiteral("graphAction"))->trigger();
    QVERIFY(dock->isVisible());
    QCOMPARE(tabs->currentWidget(), chart);
    QVERIFY(table->verticalHeader()->isHidden());
    QCOMPARE(tableTitle->text(), QStringLiteral("Population"));
    QCOMPARE(chart->chart()->margins(), QMargins(2, 2, 2, 2));
    QVERIFY(!chart->chart()->legend()->isVisible());
    QCOMPARE(variables->currentData().toString(), QStringLiteral("population"));
    QVERIFY(variables->findData(QStringLiteral("constant")) >= 0);
    QVERIFY(variables->findData(QStringLiteral("birth_rate")) < variables->findData(QStringLiteral("population")));
    QCOMPARE(datasets->count(), 1);
    QCOMPARE(datasets->item(0)->checkState(), Qt::Checked);
    QCOMPARE(table->columnCount(), 2);
    QCOMPARE(table->rowCount(), simulation->runs().front().times().size());
    QCOMPARE(table->horizontalHeaderItem(1)->text(), QStringLiteral("equilib"));
    const QModelIndex last = table->model()->index(table->rowCount() - 1, 1);
    QCOMPARE(table->item(table->rowCount() - 1, 1)->text(), QStringLiteral("1000"));
    window.findChild<QAction *>(QStringLiteral("tableAction"))->trigger();
    table->scrollTo(last);
    QTRY_VERIFY(table->viewport()->rect().intersects(table->visualRect(last)));
    QCOMPARE(table->verticalScrollBar()->value(), table->verticalScrollBar()->maximum());
    QCOMPARE(chart->chart()->series().size(), 1);
    auto *initialSeries = qobject_cast<QtCharts::QLineSeries *>(chart->chart()->series().front());
    QVERIFY(initialSeries);
    QCOMPARE(datasets->item(0)->icon().pixmap(12, 12).toImage().pixelColor(6, 6), initialSeries->pen().color());
    window.findChild<QAction *>(QStringLiteral("graphAction"))->trigger();
    QCOMPARE(tabs->currentWidget(), chart);
    window.findChild<QAction *>(QStringLiteral("tableAction"))->trigger();
    QVERIFY(tabs->currentWidget() != chart);
    window.findChild<QAction *>(QStringLiteral("graphAction"))->trigger();
    QVERIFY(!chart->grab().isNull());
    auto *timeAxis = qobject_cast<QtCharts::QValueAxis *>(chart->chart()->axes(Qt::Horizontal).front());
    auto *valueAxis = qobject_cast<QtCharts::QValueAxis *>(chart->chart()->axes(Qt::Vertical).front());
    QVERIFY(valueAxis->min() < 1000.0 && valueAxis->max() > 1000.0);
    const double initialMin = timeAxis->min();
    const double initialMax = timeAxis->max();
    const QPoint wheelPosition = chart->rect().center();
    QWheelEvent chartWheel(wheelPosition, chart->mapToGlobal(wheelPosition), QPoint(), QPoint(0, 120),
                           Qt::NoButton, Qt::NoModifier, Qt::NoScrollPhase, false);
    QApplication::sendEvent(chart->viewport(), &chartWheel);
    QTRY_VERIFY(timeAxis->max() - timeAxis->min() < initialMax - initialMin);
    const double zoomedMin = timeAxis->min();
    const QPoint panStart = chart->rect().center();
    const QPoint panEnd = panStart + QPoint(30, 20);
    QMouseEvent chartPress(QEvent::MouseButtonPress, panStart, chart->mapToGlobal(panStart), Qt::LeftButton, Qt::LeftButton, Qt::NoModifier);
    QApplication::sendEvent(chart->viewport(), &chartPress);
    QMouseEvent chartMove(QEvent::MouseMove, panEnd, chart->mapToGlobal(panEnd), Qt::NoButton, Qt::LeftButton, Qt::NoModifier);
    QApplication::sendEvent(chart->viewport(), &chartMove);
    QMouseEvent chartRelease(QEvent::MouseButtonRelease, panEnd, chart->mapToGlobal(panEnd), Qt::LeftButton, Qt::NoButton, Qt::NoModifier);
    QApplication::sendEvent(chart->viewport(), &chartRelease);
    QVERIFY(timeAxis->min() != zoomedMin);
    QMouseEvent chartDoubleClick(QEvent::MouseButtonDblClick, panStart, chart->mapToGlobal(panStart), Qt::LeftButton, Qt::LeftButton, Qt::NoModifier);
    QApplication::sendEvent(chart->viewport(), &chartDoubleClick);
    QApplication::sendEvent(chart->viewport(), &chartRelease);
    QCOMPARE(timeAxis->min(), initialMin);
    QCOMPARE(timeAxis->max(), initialMax);

    scene->clearSelection();
    scene->item(auxiliary)->setSelected(true);
    QCOMPARE(variables->currentData().toString(), QStringLiteral("population"));
    variables->setCurrentIndex(variables->findData(QStringLiteral("birth_rate")));
    window.findChild<QAction *>(QStringLiteral("graphAction"))->trigger();
    QCOMPARE(variables->currentData().toString(), QStringLiteral("birth_rate"));
    QCOMPARE(table->horizontalHeaderItem(1)->text(), QStringLiteral("equilib"));
    QCOMPARE(tableTitle->text(), QStringLiteral("birth rate"));
    QCOMPARE(table->item(table->rowCount() - 1, 1)->text(), QStringLiteral("125"));
    QCOMPARE(chart->chart()->series().size(), 1);
    QCOMPARE(chart->chart()->series().front()->name(), QStringLiteral("equilib"));
    scene->clearSelection();
    scene->item(constant)->setSelected(true);
    QCOMPARE(simulation->workbenchVariable(), auxiliary);
    window.findChild<QAction *>(QStringLiteral("graphAction"))->trigger();
    QVERIFY(scene->item(constant)->isSelected());
    QCOMPARE(simulation->workbenchVariable(), auxiliary);
    QCOMPARE(variables->currentData().toString(), QStringLiteral("birth_rate"));
    scene->clearSelection();
    scene->item(auxiliary)->setSelected(true);
    window.findChild<QAction *>(QStringLiteral("graphAction"))->trigger();
    QCOMPARE(variables->currentData().toString(), QStringLiteral("birth_rate"));
    auto *constantAxis = qobject_cast<QtCharts::QValueAxis *>(chart->chart()->axes(Qt::Vertical).front());
    QVERIFY(constantAxis->min() < 125.0 && constantAxis->max() > 125.0);
    const int populationIndex = variables->findData(QStringLiteral("population"));
    QVERIFY(populationIndex >= 0);
    variables->setCurrentIndex(populationIndex);
    QCOMPARE(simulation->workbenchVariable(), stock);
    QVERIFY(scene->item(auxiliary)->isSelected());
    const EntityId cloud = controller->createCloud(QPointF(600.0, 0.0));
    scene->clearSelection();
    scene->item(cloud)->setSelected(true);
    window.findChild<QAction *>(QStringLiteral("graphAction"))->trigger();
    QVERIFY(scene->item(cloud)->isSelected());
    QCOMPARE(simulation->workbenchVariable(), stock);

    controller->setEquation(auxiliary, QStringLiteral("Population * 0.25"));
    controller->setSimulationSettings({0.0, 1.0, 0.5, 0.5});
    QVERIFY(simulation->start(QStringLiteral("growth")));
    QTRY_COMPARE(simulation->status(), SimulationSessionStatus::Completed);
    QTRY_VERIFY(!simulation->isBusy());
    QCOMPARE(datasets->count(), 2);
    QCOMPARE(datasets->item(0)->text(), QStringLiteral("growth"));
    QCOMPARE(table->columnCount(), 3);
    QCOMPARE(table->horizontalHeaderItem(1)->text(), QStringLiteral("growth"));
    QCOMPARE(table->horizontalHeaderItem(2)->text(), QStringLiteral("equilib"));
    QCOMPARE(table->rowCount(), 3);
    QCOMPARE(table->item(1, 0)->text(), QStringLiteral("0.5"));
    QVERIFY(table->item(1, 1) && !table->item(1, 1)->text().isEmpty());
    QVERIFY(!table->item(1, 2) || table->item(1, 2)->text().isEmpty());
    QCOMPARE(chart->chart()->series().size(), 2);
    auto *firstSeries = qobject_cast<QtCharts::QLineSeries *>(chart->chart()->series().front());
    auto *secondSeries = qobject_cast<QtCharts::QLineSeries *>(chart->chart()->series().back());
    QVERIFY(firstSeries && secondSeries);
    QCOMPARE(datasets->item(0)->icon().pixmap(12, 12).toImage().pixelColor(6, 6), firstSeries->pen().color());
    QCOMPARE(datasets->item(1)->icon().pixmap(12, 12).toImage().pixelColor(6, 6), secondSeries->pen().color());
    controller->renameElement(stock, QStringLiteral("Rabbit Population"));
    QCOMPARE(variables->currentData().toString(), QStringLiteral("rabbit_population"));
    QCOMPARE(chart->chart()->series().size(), 0);
    controller->undoStack().undo();
    simulation->setWorkbenchVariableName(QStringLiteral("population"));
    QCOMPARE(variables->currentData().toString(), QStringLiteral("population"));
    const RunId unloadedRun = datasets->item(1)->data(Qt::UserRole).toULongLong();
    datasets->item(1)->setCheckState(Qt::Unchecked);
    QVERIFY(!simulation->isRunLoaded(unloadedRun));
    QCOMPARE(simulation->runs().size(), 1);
    QCOMPARE(chart->chart()->series().size(), 1);
    QCOMPARE(table->columnCount(), 2);
    QCOMPARE(table->horizontalHeaderItem(1)->text(), QStringLiteral("growth"));
    QVERIFY(simulation->setRunLoaded(unloadedRun, true));
    QCOMPARE(simulation->runs().size(), 2);

    QCOMPARE(variables->currentText(), QStringLiteral("Population"));
    QVERIFY(status->text().contains(QStringLiteral("older model")));
    QCOMPARE(table->item(table->rowCount() - 1, 1)->text(), QStringLiteral("1000"));
    QVERIFY(!table->item(-1, 0));
    window.findChild<QAction *>(QStringLiteral("tableAction"))->trigger();
    table->setFocus();
    table->clearSelection();
    table->setRangeSelected(QTableWidgetSelectionRange(0, 0, 1, 1), true);
    QCOMPARE(table->selectedRanges().size(), 1);
    QStringList expectedLines;
    for (int row = 0; row < 2; ++row)
        expectedLines.push_back(table->item(row, 0)->text() + QChar('\t') + table->item(row, 1)->text());
    QTest::keyClick(table, Qt::Key_C, Qt::ControlModifier);
    QCOMPARE(QApplication::clipboard()->text(), expectedLines.join(QChar('\n')));

    controller->replaceDocument(Document());
    QVERIFY(simulation->runs().isEmpty());
    QCOMPARE(simulation->workbenchVariable(), EntityId(0));
    QVERIFY(dock->isVisible());
    QCOMPARE(table->rowCount(), 0);
    QCOMPARE(chart->chart()->series().size(), 0);

    controller->createVariable(ElementKind::Stock, QPointF());
    QTRY_COMPARE(variables->count(), 1);
    QCOMPARE(variables->currentData().toString(), QStringLiteral("stock1"));
    QCOMPARE(simulation->workbenchNameKey(), QStringLiteral("stock1"));
    controller->setInitialEquation(controller->document().findByName("Stock1")->id(), QStringLiteral("10"));
    QVERIFY(simulation->start(QStringLiteral("fallback")));
    QTRY_COMPARE(simulation->status(), SimulationSessionStatus::Completed);
    QTRY_VERIFY(!simulation->isBusy());
    QTRY_COMPARE(variables->currentData().toString(), QStringLiteral("stock1"));
    QCOMPARE(table->rowCount(), simulation->runs().front().times().size());
    QCOMPARE(chart->chart()->series().size(), 1);
}

void TestEditor::causesStripGraph()
{
    MainWindow window;
    window.show();
    QVERIFY(QTest::qWaitForWindowExposed(&window));
    auto *controller = window.findChild<DocumentController *>();
    auto *simulation = window.findChild<SimulationController *>();
    auto *scene = window.findChild<DiagramScene *>();
    auto *strip = window.findChild<CausesStripWidget *>();
    QVERIFY(controller && simulation && scene && strip);

    window.findChild<QAction *>(QStringLiteral("causesStripAction"))->trigger();
    QVERIFY(strip->charts().isEmpty());

    const EntityId population = controller->createVariable(ElementKind::Stock, QPointF(0.0, 0.0));
    controller->renameElement(population, QStringLiteral("Population"));
    controller->setInitialEquation(population, QStringLiteral("1000"));
    const EntityId source = controller->createCloud(QPointF(-300.0, 0.0));
    const EntityId sink = controller->createCloud(QPointF(300.0, 0.0));
    const EntityId births = controller->createFlow(source, population);
    controller->renameElement(births, QStringLiteral("births"));
    controller->setEquation(births, QStringLiteral("Population * birth_rate"));
    const EntityId deaths = controller->createFlow(population, sink);
    controller->renameElement(deaths, QStringLiteral("deaths"));
    controller->setEquation(deaths, QStringLiteral("Population * death_rate"));
    const EntityId birthRate = controller->createVariable(ElementKind::Variable, QPointF(0.0, 150.0));
    controller->renameElement(birthRate, QStringLiteral("birth rate"));
    controller->setEquation(birthRate, QStringLiteral("0.125"));
    const EntityId deathRate = controller->createVariable(ElementKind::Variable, QPointF(0.0, 300.0));
    controller->renameElement(deathRate, QStringLiteral("death rate"));
    controller->setEquation(deathRate, QStringLiteral("0.05"));
    controller->setSimulationSettings({0.0, 1.0, 1.0, 1.0});
    scene->item(population)->setSelected(true);

    QVERIFY(simulation->start(QStringLiteral("base")));
    QTRY_COMPARE(simulation->status(), SimulationSessionStatus::Completed);
    const SimulationRun base = simulation->runs().front();
    QCOMPARE(base.causes(QStringLiteral("population")).size(), 2);
    QCOMPARE(base.causes(QStringLiteral("births")).size(), 2);

    window.findChild<QAction *>(QStringLiteral("causesStripAction"))->trigger();
    auto charts = strip->charts();
    QCOMPARE(charts.size(), 3);
    const QStringList expectedTitles {QStringLiteral("Population"), QStringLiteral("births"), QStringLiteral("deaths")};
    for (int index = 0; index < charts.size(); ++index) {
        QCOMPARE(charts[index]->chart()->title(), expectedTitles[index]);
        QCOMPARE(charts[index]->chart()->series().size(), 1);
        QCOMPARE(charts[index]->chart()->margins(), QMargins(2, 2, 2, 2));
        QVERIFY(!charts[index]->chart()->legend()->isVisible());
    }

    const EntityId migrationRate = controller->createVariable(ElementKind::Variable, QPointF(0.0, 450.0));
    controller->renameElement(migrationRate, QStringLiteral("migration rate"));
    controller->setEquation(migrationRate, QStringLiteral("0.01"));
    const EntityId migrationSource = controller->createCloud(QPointF(-300.0, 200.0));
    const EntityId migration = controller->createFlow(migrationSource, population);
    controller->renameElement(migration, QStringLiteral("migration"));
    controller->setEquation(migration, QStringLiteral("Population * migration_rate"));
    QVERIFY(simulation->start(QStringLiteral("expanded")));
    QTRY_COMPARE(simulation->status(), SimulationSessionStatus::Completed);
    QCOMPARE(simulation->runs().size(), 2);
    QCOMPARE(simulation->runs().at(0).causes(QStringLiteral("population")).size(), 3);
    QCOMPARE(simulation->runs().at(1).causes(QStringLiteral("population")).size(), 2);
    QTRY_VERIFY(strip->charts().size() == 4);
    charts = strip->charts();
    const QStringList expandedTitles {QStringLiteral("Population"), QStringLiteral("births"),
        QStringLiteral("deaths"), QStringLiteral("migration")};
    for (int index = 0; index < charts.size(); ++index)
        QCOMPARE(charts[index]->chart()->title(), expandedTitles[index]);
    QCOMPARE(charts[0]->chart()->series().size(), 2);
    QCOMPARE(charts[3]->chart()->series().size(), 1);

    window.findChild<QAction *>(QStringLiteral("causesStripAction"))->trigger();
    auto *migrationAxis = qobject_cast<QtCharts::QValueAxis *>(charts[3]->chart()->axes(Qt::Horizontal).front());
    const double initialMin = migrationAxis->min();
    const double initialMax = migrationAxis->max();
    QVERIFY(strip->isVisible());
    QVERIFY(charts[0]->isVisible());
    const QPoint wheelPosition = charts[0]->rect().center();
    QWheelEvent wheel(wheelPosition, charts[0]->mapToGlobal(wheelPosition), QPoint(), QPoint(0, 120),
        Qt::NoButton, Qt::NoModifier, Qt::NoScrollPhase, false);
    QApplication::sendEvent(charts[0]->viewport(), &wheel);
    QTRY_VERIFY(migrationAxis->max() - migrationAxis->min() < initialMax - initialMin);
    QMouseEvent doubleClick(QEvent::MouseButtonDblClick, wheelPosition, charts[0]->mapToGlobal(wheelPosition),
        Qt::LeftButton, Qt::LeftButton, Qt::NoModifier);
    QApplication::sendEvent(charts[0]->viewport(), &doubleClick);
    QTRY_VERIFY(migrationAxis->min() == initialMin && migrationAxis->max() == initialMax);

    scene->clearSelection();
    scene->item(births)->setSelected(true);
    window.findChild<QAction *>(QStringLiteral("causesStripAction"))->trigger();
    QCOMPARE(strip->charts().size(), 4);
    auto *variables = window.findChild<QComboBox *>(QStringLiteral("workbenchVariableCombo"));
    QVERIFY(variables);
    variables->setCurrentIndex(variables->findData(QStringLiteral("births")));
    QTRY_COMPARE(strip->charts().size(), 3);
    charts = strip->charts();
    QCOMPARE(charts[0]->chart()->title(), QStringLiteral("births"));
    QCOMPARE(charts[1]->chart()->title(), QStringLiteral("birth rate"));
    QCOMPARE(charts[2]->chart()->title(), QStringLiteral("Population"));
}

void TestEditor::runsCompare()
{
    MainWindow window;
    auto *controller = window.findChild<DocumentController *>();
    auto *simulation = window.findChild<SimulationController *>();
    QVERIFY(controller && simulation);
    QTemporaryDir directory;
    QVERIFY(directory.isValid());
    simulation->configureDocument(directory.filePath(QStringLiteral("compare.qds")), false, {});
    const EntityId stock = controller->createVariable(ElementKind::Stock, QPointF());
    controller->setInitialEquation(stock, QStringLiteral("100"));
    QVERIFY(controller->setModelParameter(stock, true));
    const EntityId alpha = controller->createVariable(ElementKind::Variable, QPointF());
    controller->renameElement(alpha, QStringLiteral("alpha"));
    controller->setEquation(alpha, QStringLiteral("2"));
    controller->setUnit(alpha, QStringLiteral("unit"));
    QVERIFY(controller->setModelParameter(alpha, true));
    const EntityId fixed = controller->createVariable(ElementKind::Variable, QPointF());
    controller->renameElement(fixed, QStringLiteral("fixed"));
    controller->setEquation(fixed, QStringLiteral("5"));
    const EntityId lookup = controller->createLookup(QPointF(200.0, 0.0));
    controller->renameElement(lookup, QStringLiteral("Demand Curve"));
    const auto baseDefinition = LookupDefinition::create({0.0, 1.0}, {2.0, 2.0}, LookupKind::Continuous);
    const auto highDefinition = LookupDefinition::create({0.0, 1.0}, {3.0, 3.0}, LookupKind::Continuous);
    const auto alternatives = baseDefinition && highDefinition
        ? LookupAlternatives::create({LookupAlternative(QStringLiteral("base"), QStringLiteral("Base"), *baseDefinition),
              LookupAlternative(QStringLiteral("high"), QStringLiteral("High"), *highDefinition)}, QStringLiteral("base"))
        : std::nullopt;
    QVERIFY(alternatives && controller->setLookupAlternatives(lookup, *alternatives));
    QVERIFY(controller->setModelParameter(lookup, true));
    controller->setSimulationSettings({0.0, 1.0, 1.0, 1.0});

    QVERIFY(simulation->start(QStringLiteral("base")));
    QTRY_COMPARE(simulation->status(), SimulationSessionStatus::Completed);
    QTRY_VERIFY(!simulation->isBusy());
    const SimulationRun base = simulation->runs().front();
    auto *table = window.findChild<QTableView *>(QStringLiteral("runsCompareTable"));
    auto *model = qobject_cast<RunsCompareModel *>(table->model());
    QVERIFY(table && model);
    QAction *compareAction = window.findChild<QAction *>(QStringLiteral("runsCompareAction"));
    QCOMPARE(compareAction->text(), QStringLiteral("Compare Parameters"));
    compareAction->trigger();
    QCOMPARE(model->rowCount(), 3);
    QCOMPARE(model->columnCount(), 3);
    QCOMPARE(model->headerData(0, Qt::Horizontal).toString(), QStringLiteral("Parameter"));
    QCOMPARE(model->headerData(2, Qt::Horizontal).toString(), QStringLiteral("base"));
    const auto row = [model](const QString &name) {
        for (int index = 0; index < model->rowCount(); ++index) {
            if (model->data(model->index(index, 0)).toString() == name)
                return index;
        }
        return -1;
    };
    const int alphaRow = row(QStringLiteral("alpha"));
    const int stockRow = row(QStringLiteral("Stock1"));
    const int lookupRow = row(QStringLiteral("Demand Curve"));
    QVERIFY(alphaRow >= 0 && stockRow >= 0 && lookupRow >= 0);
    QCOMPARE(row(QStringLiteral("fixed")), -1);
    QCOMPARE(model->data(model->index(alphaRow, 1)).toString(), QStringLiteral("unit"));
    QCOMPARE(model->data(model->index(alphaRow, 2)).toString(), QStringLiteral("2"));
    QCOMPARE(model->data(model->index(stockRow, 2)).toString(), QStringLiteral("100"));
    QCOMPARE(model->data(model->index(lookupRow, 2)).toString(), QStringLiteral("Base"));
    QCOMPARE(model->data(model->index(lookupRow, 2), Qt::ToolTipRole).toString(), QStringLiteral("base"));

    controller->setModelParameterValue(alpha, 3.0);
    controller->setModelParameterValue(stock, 120.0);
    controller->setModelParameterChoice(lookup, QStringLiteral("high"));
    QVERIFY(simulation->start(QStringLiteral("expanded")));
    QTRY_COMPARE(simulation->status(), SimulationSessionStatus::Completed);
    QTRY_VERIFY(!simulation->isBusy());
    QCOMPARE(simulation->runs().size(), 2);
    QTRY_COMPARE(model->columnCount(), 4);
    QCOMPARE(model->headerData(2, Qt::Horizontal).toString(), QStringLiteral("expanded"));
    QCOMPARE(model->headerData(3, Qt::Horizontal).toString(), QStringLiteral("base"));
    QCOMPARE(model->data(model->index(alphaRow, 2)).toString(), QStringLiteral("3"));
    QCOMPARE(model->data(model->index(alphaRow, 3)).toString(), QStringLiteral("2"));
    QCOMPARE(model->data(model->index(stockRow, 2)).toString(), QStringLiteral("120"));
    QCOMPARE(model->data(model->index(stockRow, 3)).toString(), QStringLiteral("100"));
    QCOMPARE(model->data(model->index(lookupRow, 2)).toString(), QStringLiteral("High"));
    QCOMPARE(model->data(model->index(lookupRow, 3)).toString(), QStringLiteral("Base"));

    const SimulationRun missingChoice = base.withLookupChoices({});
    model->setRuns({missingChoice}, controller->document(), *simulation);
    QCOMPARE(model->data(model->index(lookupRow, 2)).toString(), QStringLiteral("—"));
    QCOMPARE(model->data(model->index(alphaRow, 2)).toString(), QStringLiteral("2"));
    const SimulationRun unknownChoice = base.withLookupChoices({{QStringLiteral("Demand Curve"),
        QStringLiteral("demand_curve"), QStringLiteral("missing"), QStringLiteral("Missing")}});
    model->setRuns({unknownChoice}, controller->document(), *simulation);
    QCOMPARE(model->data(model->index(lookupRow, 2)).toString(), QStringLiteral("—"));
    model->setRuns(simulation->runs(), controller->document(), *simulation);

    controller->setEquation(fixed, QStringLiteral("8"));
    QTRY_COMPARE(model->data(model->index(alphaRow, 2)).toString(), QStringLiteral("—"));
    QCOMPARE(model->data(model->index(alphaRow, 3)).toString(), QStringLiteral("—"));
    QVERIFY(model->statusMessage().contains(QStringLiteral("base")));
    auto *compareStatus = window.findChild<QLabel *>(QStringLiteral("compareStatusLabel"));
    QVERIFY(compareStatus && compareStatus->text().contains(QStringLiteral("base")));

    QVERIFY(simulation->setRunLoaded(base.id(), false));
    QTRY_COMPARE(model->columnCount(), 3);
    QCOMPARE(model->rowCount(), 3);
    QVERIFY(simulation->setRunLoaded(base.id(), true));
    QTRY_COMPARE(model->columnCount(), 4);
    QVERIFY(model->statusMessage().contains(QStringLiteral("External")));
    QCOMPARE(model->data(model->index(alphaRow, 3)).toString(), QStringLiteral("—"));
}

void TestEditor::resultsAutoOpenCurrentRun()
{
    MainWindow window;
    window.show();
    QVERIFY(QTest::qWaitForWindowExposed(&window));
    auto *controller = window.findChild<DocumentController *>();
    auto *simulation = window.findChild<SimulationController *>();
    auto *dock = window.findChild<QDialog *>(QStringLiteral("runResultsDialog"));
    auto *runs = window.findChild<QComboBox *>(QStringLiteral("resultsRunCombo"));
    auto *datasets = window.findChild<QListWidget *>(QStringLiteral("datasetsList"));
    auto *tabs = window.findChild<QTabWidget *>();
    auto *chart = window.findChild<TimeSeriesChartWidget *>();
    QVERIFY(controller && simulation && dock && !runs && datasets && tabs && chart);
    const EntityId stock = controller->createVariable(ElementKind::Stock, QPointF());
    controller->setInitialEquation(stock, QStringLiteral("1000"));

    QVERIFY(simulation->start(QStringLiteral("current")));
    QTRY_COMPARE(simulation->status(), SimulationSessionStatus::Completed);
    QTRY_VERIFY(!simulation->isBusy());
    QVERIFY(dock->isVisible());
    QCOMPARE(datasets->item(0)->text(), QStringLiteral("current"));
    QCOMPARE(tabs->currentWidget(), chart);

    dock->hide();
    QVERIFY(simulation->start(QStringLiteral("unchanged")));
    QTRY_COMPARE(simulation->status(), SimulationSessionStatus::Completed);
    QTRY_VERIFY(!simulation->isBusy());
    QVERIFY(dock->isVisible());
    QCOMPARE(datasets->item(0)->text(), QStringLiteral("unchanged"));

    dock->hide();
    QVERIFY(controller->setSimulationSettings({0.0, 100000.0, 1.0, 1.0}));
    QVERIFY(simulation->start(QStringLiteral("outdated")));
    controller->setInitialEquation(stock, QStringLiteral("1001"));
    QTRY_COMPARE(simulation->status(), SimulationSessionStatus::Completed);
    QTRY_VERIFY(!simulation->isBusy());
    QVERIFY(!dock->isVisible());
    QCOMPARE(simulation->lastRunName(), QStringLiteral("outdated"));
    const auto &completed = simulation->runs().front();
    QVERIFY(simulation->isOutdated(completed));
}

void TestEditor::simulationSettingsAction()
{
    MainWindow window;
    auto *action = window.findChild<QAction *>("simulationSettingsAction");
    auto *documents = window.findChild<DocumentController *>();
    QVERIFY(action && documents);
    const int commandCount = documents->undoStack().count();
    QTimer::singleShot(0, &window, []() {
        auto *dialog = qobject_cast<SettingsDialog *>(QApplication::activeModalWidget());
        if (!dialog)
            return;
        verifySettingsDialogPresentation(dialog, 6);
        dialog->findChild<QDoubleSpinBox *>("timeStep")->setValue(0.5);
        dialog->findChild<QDoubleSpinBox *>("finalTime")->setValue(10.0);
        dialog->findChild<QComboBox *>("integrationMethod")->setCurrentIndex(1);
        auto *checkpoint = dialog->findChild<QSpinBox *>("checkpointInterval");
        QVERIFY(checkpoint);
        QCOMPARE(checkpoint->value(), 1024);
        checkpoint->setValue(64);
        dialog->accept();
    });
    action->trigger();
    QCOMPARE(documents->document().simulationSettings().timeStep(), 0.5);
    QCOMPARE(documents->document().simulationSettings().savePeriod(), 0.5);
    QCOMPARE(documents->document().simulationSettings().finalTime(), 10.0);
    QCOMPARE(documents->document().simulationSettings().integrationMethod(), IntegrationMethod::RungeKutta4);
    QCOMPARE(documents->document().interactiveSimulationSettings().checkpointIntervalSteps(), quint64(64));
    QCOMPARE(documents->undoStack().count(), commandCount + 1);
    documents->undoStack().undo();
    QCOMPARE(documents->document().simulationSettings(), SimulationSettings {});
    QCOMPARE(documents->document().interactiveSimulationSettings(), InteractiveSimulationSettings {});

    const quint64 definitionRevision = documents->definitionRevision();
    const quint64 planRevision = documents->planRevision();
    QVERIFY(documents->setInteractiveSimulationSettings(InteractiveSimulationSettings(0)));
    QCOMPARE(documents->definitionRevision(), definitionRevision);
    QCOMPARE(documents->planRevision(), planRevision);
    QCOMPARE(documents->document().interactiveSimulationSettings().checkpointIntervalSteps(), quint64(0));
    documents->undoStack().undo();
    QCOMPARE(documents->document().interactiveSimulationSettings(), InteractiveSimulationSettings {});
    documents->undoStack().redo();
    QCOMPARE(documents->document().interactiveSimulationSettings().checkpointIntervalSteps(), quint64(0));
}

void TestEditor::appSettingsDialog()
{
    TestSettingsScope settingsScope;
    MainWindow window;
    auto *controller = window.findChild<DocumentController *>();
    auto *scene = window.findChild<DiagramScene *>();
    QAction *action = window.findChild<QAction *>(QStringLiteral("appSettingsAction"));
    QVERIFY(controller && scene && action);
    auto *autoSaveTimer = window.findChild<QTimer *>(QStringLiteral("autoSaveTimer"));
    QVERIFY(autoSaveTimer && autoSaveTimer->isActive());
    const EntityId variable = controller->createVariable(ElementKind::Variable, QPointF());
    const int commandCount = controller->undoStack().count();
    const quint64 planRevision = controller->planRevision();

    QTimer::singleShot(0, &window, [&window, controller, variable, commandCount, planRevision, autoSaveTimer]() {
        auto *dialog = qobject_cast<SettingsDialog *>(QApplication::activeModalWidget());
        QVERIFY(dialog);
        QCOMPARE(dialog->pageCount(), 3);
        auto *list = dialog->findChild<QListWidget *>(QStringLiteral("settingsPageList"));
        auto *apply = dialog->findChild<QPushButton *>(QStringLiteral("settingsApplyButton"));
        auto *fontFamily = dialog->findChild<QFontComboBox *>(QStringLiteral("appearanceFontFamily"));
        auto *fontSize = dialog->findChild<QSpinBox *>(QStringLiteral("appearanceFontSize"));
        auto *iconScale = dialog->findChild<QDoubleSpinBox *>(QStringLiteral("appearanceIconScale"));
        auto *language = dialog->findChild<QComboBox *>(QStringLiteral("appearanceLanguage"));
        auto *autoSave = dialog->findChild<QCheckBox *>(QStringLiteral("sessionAutoSaveEnabled"));
        QVERIFY(list && apply && fontFamily && fontSize && iconScale && language && autoSave);
        QVERIFY(autoSave->isChecked());
        QCOMPARE(iconScale->text(), QStringLiteral("1.2"));
        QCOMPARE(list->count(), 3);
        QVERIFY(!list->item(0)->icon().isNull());
        QVERIFY(!apply->isEnabled());
        autoSave->setChecked(false);
        fontFamily->setCurrentFont(QFont(QStringLiteral("Arial"), 14));
        fontSize->setValue(14);
        iconScale->setValue(1.0);
        QCOMPARE(iconScale->text(), QStringLiteral("1"));
        language->setCurrentIndex(language->findData(QStringLiteral("en")));
        QVERIFY(apply->isEnabled());
        apply->click();
        QVERIFY(!apply->isEnabled());
        QCOMPARE(QApplication::font().family(), QStringLiteral("Arial"));
        QCOMPARE(QApplication::font().pixelSize(), 14);
        for (QToolBar *toolBar : window.findChildren<QToolBar *>())
            QCOMPARE(toolBar->iconSize(), QSize(14, 14));
        auto *item = dynamic_cast<VariableItem *>(window.findChild<DiagramScene *>()->item(variable));
        QVERIFY(item);
        QCOMPARE(item->labelFont().family(), QStringLiteral("Arial"));
        QCOMPARE(item->labelFont().pixelSize(), 14);
        auto *chart = window.findChild<TimeSeriesChartWidget *>();
        QVERIFY(chart);
        QCOMPARE(chart->chart()->titleFont().pixelSize(), 14);
        QCOMPARE(window.findChild<QDockWidget *>(QStringLiteral("modelDock"))->font().pixelSize(), 14);
        QCOMPARE(controller->undoStack().count(), commandCount);
        QCOMPARE(controller->planRevision(), planRevision);
        QVERIFY(!autoSaveTimer->isActive());
        dialog->findChild<QPushButton *>(QStringLiteral("settingsOkButton"))->click();
    });
    action->trigger();
    QSettings store;
    QCOMPARE(store.value(QStringLiteral("appearance/fontFamily")).toString(), QStringLiteral("Arial"));
    QCOMPARE(store.value(QStringLiteral("appearance/fontPixelSize")).toInt(), 14);
    QCOMPARE(store.value(QStringLiteral("appearance/iconSizeScale")).toDouble(), 1.0);
    QCOMPARE(store.value(QStringLiteral("appearance/language")).toString(), QStringLiteral("en"));
    QVERIFY(!store.value(QStringLiteral("session/autoSaveEnabled")).toBool());

    MainWindow restored;
    auto *restoredAutoSaveTimer = restored.findChild<QTimer *>(QStringLiteral("autoSaveTimer"));
    QVERIFY(restoredAutoSaveTimer && !restoredAutoSaveTimer->isActive());
    for (QToolBar *toolBar : restored.findChildren<QToolBar *>())
        QCOMPARE(toolBar->iconSize(), QSize(14, 14));
    QCOMPARE(restored.font().pixelSize(), 14);

    SettingsDialog cancelled;
    cancelled.addPage(new AppearanceSettingsPage);
    cancelled.findChild<QSpinBox *>(QStringLiteral("appearanceFontSize"))->setValue(20);
    cancelled.reject();
    QCOMPARE(loadAppearanceSettings().fontPixelSize, 14);

    store.setValue(QStringLiteral("appearance/fontPixelSize"), 0);
    store.setValue(QStringLiteral("appearance/iconSizeScale"), -1.0);
    store.setValue(QStringLiteral("appearance/language"), QStringLiteral("unknown"));
    const AppearanceSettings fallback = loadAppearanceSettings();
    const AppearanceSettings defaults = defaultAppearanceSettings();
    QVERIFY(defaults.autoSaveEnabled);
#ifdef Q_OS_WIN
    if (QLocale::system().language() == QLocale::Chinese)
        QCOMPARE(defaults.fontFamily, QStringLiteral("Microsoft YaHei"));
#endif
    QCOMPARE(defaults.iconSizeScale, 1.2);
    QCOMPARE(fallback.fontPixelSize, defaults.fontPixelSize);
    QCOMPARE(fallback.iconSizeScale, defaults.iconSizeScale);
    QCOMPARE(fallback.language, QStringLiteral("system"));
}

void TestEditor::appSettingsTooltips()
{
    TestSettingsScope settingsScope;
    SettingsDialog dialog;
    dialog.addPage(new AppearanceSettingsPage);
    dialog.addPage(new EditingSettingsPage);
    dialog.addPage(new SessionSettingsPage);
    verifySettingsDialogPresentation(&dialog, 3);
    const QStringList controlNames {
        QStringLiteral("appearanceFontFamily"),
        QStringLiteral("appearanceFontSize"),
        QStringLiteral("appearanceIconScale"),
        QStringLiteral("appearanceLanguage"),
        QStringLiteral("canvasDeleteAction"),
        QStringLiteral("sessionAutoSaveEnabled")
    };
    for (const QString &name : controlNames) {
        const QWidget *control = dialog.findChild<QWidget *>(name);
        QVERIFY2(control, qPrintable(name));
        QVERIFY2(!control->toolTip().trimmed().isEmpty(), qPrintable(name));
    }
    QVERIFY(dialog.findChild<QWidget *>(QStringLiteral("appearanceLanguage"))->toolTip().contains(
        QStringLiteral("restarting")));
    QVERIFY(dialog.findChild<QWidget *>(QStringLiteral("appearanceIconScale"))->toolTip().contains(
        QStringLiteral("1.2")));
    QVERIFY(dialog.findChild<QWidget *>(QStringLiteral("canvasDeleteAction"))->toolTip().contains(
        QStringLiteral("every View")));
}

void TestEditor::documentationActions()
{
    QTemporaryDir root;
    QVERIFY(root.isValid());
    const QByteArray previousRoot = qgetenv("QDS_DOCUMENTATION_ROOT");
    qputenv("QDS_DOCUMENTATION_ROOT", root.path().toUtf8());
    for (const QString &language : {QStringLiteral("zh-CN"), QStringLiteral("en")}) {
        QVERIFY(QDir().mkpath(root.filePath(language)));
        QFile guide(root.filePath(language + QStringLiteral("/user-guide.html")));
        QVERIFY(guide.open(QIODevice::WriteOnly));
        guide.write("<html><body>Guide</body></html>");
    }

    MainWindow window;
    auto *guide = window.findChild<QAction *>(QStringLiteral("userGuideAction"));
    auto *reference = window.findChild<QAction *>(QStringLiteral("modelingReferenceAction"));
    auto *about = window.findChild<QAction *>(QStringLiteral("aboutAction"));
    auto *helpMenu = window.findChild<QMenu *>(QStringLiteral("helpMenu"));
    QVERIFY(guide && reference && about && helpMenu);
    QCOMPARE(guide->shortcut(), QKeySequence(Qt::Key_F1));
    QCOMPARE(helpMenu->actions(), (QList<QAction *> {guide, reference, helpMenu->actions().at(2), about}));
    QVERIFY(helpMenu->actions().at(2)->isSeparator());
    QCOMPARE(documentationFilePath(DocumentationKind::UserGuide, QStringLiteral("zh_CN")),
        root.filePath(QStringLiteral("zh-CN/user-guide.html")));
    QCOMPARE(documentationFilePath(DocumentationKind::ModelingReference, QStringLiteral("en")),
        root.filePath(QStringLiteral("en/modeling-reference.html")));
    QVERIFY(documentationUrl(DocumentationKind::UserGuide).isLocalFile());
    QDesktopServices::setUrlHandler(QStringLiteral("file"), this, "captureDocumentationUrl");
    guide->trigger();
    QDesktopServices::unsetUrlHandler(QStringLiteral("file"));
    QCOMPARE(m_documentationUrl, documentationUrl(DocumentationKind::UserGuide));

    const quint64 definitionRevision = window.findChild<DocumentController *>()->definitionRevision();
    QString error;
    QVERIFY(!openDocumentation(DocumentationKind::ModelingReference, &error));
    QVERIFY(error.contains(QStringLiteral("modeling-reference.html")));
    QTimer::singleShot(0, &window, []() {
        auto *message = qobject_cast<QMessageBox *>(QApplication::activeModalWidget());
        QVERIFY(message);
        QCOMPARE(message->windowTitle(), QStringLiteral("Documentation"));
        message->reject();
    });
    reference->trigger();
    QCOMPARE(window.findChild<DocumentController *>()->definitionRevision(), definitionRevision);
    if (previousRoot.isEmpty())
        qunsetenv("QDS_DOCUMENTATION_ROOT");
    else
        qputenv("QDS_DOCUMENTATION_ROOT", previousRoot);
}

void TestEditor::aboutDialog()
{
    MainWindow window;
    auto *controller = window.findChild<DocumentController *>();
    auto *simulation = window.findChild<SimulationController *>();
    auto *scene = window.findChild<DiagramScene *>();
    auto *aboutAction = window.findChild<QAction *>(QStringLiteral("aboutAction"));
    auto *helpMenu = window.findChild<QMenu *>(QStringLiteral("helpMenu"));
    QVERIFY(controller && simulation && scene && aboutAction && helpMenu);
    QCOMPARE(helpMenu->actions().size(), 4);
    QCOMPARE(helpMenu->actions().at(2)->isSeparator(), true);
    QCOMPARE(helpMenu->actions().back(), aboutAction);
    QCOMPARE(aboutAction->menuRole(), QAction::AboutRole);

    const int commandCount = controller->undoStack().count();
    const quint64 definitionRevision = controller->definitionRevision();
    const quint64 planRevision = controller->planRevision();
    const bool locked = scene->editingLocked();
    const int runCount = simulation->runEntries().size();
    const QString previousVersion = QCoreApplication::applicationVersion();
    const QString version = QStringLiteral(QDS_APPLICATION_VERSION);
    QCoreApplication::setApplicationVersion(version);

    QTimer::singleShot(0, &window, [version]() {
        auto *dialog = qobject_cast<AboutDialog *>(QApplication::activeModalWidget());
        QVERIFY(dialog);
        QVERIFY(dialog->isModal());
        QCOMPARE(dialog->windowTitle(), QStringLiteral("About ZhiChangSim"));
        QCOMPARE(dialog->findChild<QLabel *>(QStringLiteral("aboutVersionLabel"))->text(),
            QStringLiteral("Version: ") + version);
        QCOMPARE(dialog->findChild<QLabel *>(QStringLiteral("aboutQtLabel"))->text(),
            QStringLiteral("Built with Qt ") + QString::fromLatin1(qVersion()));
        auto *project = dialog->findChild<QLabel *>(QStringLiteral("aboutProjectLabel"));
        QVERIFY(project);
        QVERIFY(project->text().contains(QStringLiteral("https://github.com/royqh1979/ZhiChangSim")));
        QVERIFY(project->openExternalLinks());
        auto *license = dialog->findChild<QPlainTextEdit *>(QStringLiteral("aboutLicenseText"));
        QVERIFY(license);
        QVERIFY(license->isReadOnly());
        QVERIFY(license->toPlainText().contains(QStringLiteral("GNU General Public License")));
        QVERIFY(license->toPlainText().contains(QStringLiteral("version 3")));
        QTest::keyClick(dialog, Qt::Key_Escape);
    });
    aboutAction->trigger();

    QTimer::singleShot(0, &window, []() {
        auto *dialog = qobject_cast<AboutDialog *>(QApplication::activeModalWidget());
        QVERIFY(dialog);
        auto *close = dialog->findChild<QPushButton *>(QStringLiteral("aboutCloseButton"));
        QVERIFY(close);
        close->click();
    });
    aboutAction->trigger();
    QCoreApplication::setApplicationVersion(previousVersion);

    QCOMPARE(controller->undoStack().count(), commandCount);
    QCOMPARE(controller->definitionRevision(), definitionRevision);
    QCOMPARE(controller->planRevision(), planRevision);
    QCOMPARE(scene->editingLocked(), locked);
    QCOMPARE(simulation->runEntries().size(), runCount);
}

void TestEditor::stockInitialValuePresentation()
{
    DocumentController controller;
    DiagramScene scene(&controller);
    const EntityId stock = controller.createVariable(ElementKind::Stock, QPointF());
    const EntityId cloud = controller.createCloud(QPointF(200.0, 0.0));
    const EntityId births = controller.createFlow(cloud, stock);
    const EntityId deaths = controller.createFlow(stock, cloud);
    controller.renameElement(stock, "Population");
    controller.renameElement(births, "births");
    controller.renameElement(deaths, "deaths");
    controller.setInitialEquation(stock, "1000");
    ModelElementEditorDialog stockDialog(&controller, stock);
    auto *label = stockDialog.findChild<QLabel *>("equationLabel");
    auto *equation = stockDialog.findChild<EquationEditor *>("equationEdit");
    auto *flows = stockDialog.findChild<QLineEdit *>("flowsEdit");
    QVERIFY(label && equation && flows);
    QCOMPARE(label->text(), QStringLiteral("Initial value"));
    QCOMPARE(equation->text(), QStringLiteral("1000"));
    QVERIFY(flows->isVisibleTo(&stockDialog));
    QVERIFY(flows->text().contains("births"));
    QVERIFY(flows->text().contains("deaths"));

    ModelElementEditorDialog flowDialog(&controller, births);
    QCOMPARE(flowDialog.findChild<QLabel *>("equationLabel")->text(), QStringLiteral("Equation"));
    QVERIFY(!flowDialog.findChild<QLineEdit *>("flowsEdit")->isVisibleTo(&flowDialog));
    QVERIFY(scene.item(stock));
}

void TestEditor::recoveryRestoresWorkspace()
{
    QStandardPaths::setTestModeEnabled(true);
    const QString path = QStandardPaths::writableLocation(QStandardPaths::AppDataLocation)
        + QStringLiteral("/recovery.qds");
    QVERIFY(QDir().mkpath(QFileInfo(path).absolutePath()));
    QFile::remove(path);
    Document document;
    document.createVariable(kDefaultViewId, ElementKind::Stock, {123.5, 456.25});
    MainWindow window;
    window.show();
    QVERIFY(QTest::qWaitForWindowExposed(&window));
    auto *view = window.findChild<DiagramView *>();
    QVERIFY(view);
    view->setTransform(QTransform::fromScale(0.66, 0.66));
    view->centerOn(QPointF(123.5, 456.25));
    qds::io::Workspace expected;
    qds::io::ViewWorkspace expectedViewport;
    expectedViewport.viewId = kDefaultViewId;
    expectedViewport.hasViewport = true;
    expectedViewport.zoom = view->transform().m11();
    const QPointF expectedCenter = view->mapToScene(view->viewport()->rect().center());
    expectedViewport.center = {expectedCenter.x(), expectedCenter.y()};
    expectedViewport.hasScrollValues = true;
    expectedViewport.scrollX = view->horizontalScrollBar()->value();
    expectedViewport.scrollY = view->verticalScrollBar()->value();
    expected.views = {expectedViewport};
    QString error;
    QVERIFY2(qds::io::DocumentFile::save(path, document, expected, &error), qPrintable(error));

    view->resetTransform();
    view->centerOn(QPointF());
    QTimer::singleShot(0, &window, []() {
        auto *message = qobject_cast<QMessageBox *>(QApplication::activeModalWidget());
        if (message)
            message->button(QMessageBox::Yes)->click();
    });
    window.offerRecovery();
    QCOMPARE(view->transform().m11(), expectedViewport.zoom);
    const QPointF center = view->mapToScene(view->viewport()->rect().center());
    QVERIFY(QLineF(center, expectedCenter).length() < 4.0);
    const QRectF visibleScene = view->mapToScene(view->viewport()->rect()).boundingRect();
    QVERIFY(visibleScene.intersects(view->scene()->itemsBoundingRect()));
    QFile::remove(path);
    QStandardPaths::setTestModeEnabled(false);
}

void TestEditor::normalCloseDeletesRecovery()
{
    QStandardPaths::setTestModeEnabled(true);
    const QString path = QStandardPaths::writableLocation(QStandardPaths::AppDataLocation)
        + QStringLiteral("/recovery.qds");
    QVERIFY(QDir().mkpath(QFileInfo(path).absolutePath()));
    const auto writeRecovery = [&path]() {
        Document document;
        QString error;
        QVERIFY2(qds::io::DocumentFile::save(path, document, qds::io::Workspace {}, &error), qPrintable(error));
    };

    {
        MainWindow window;
        auto *controller = window.findChild<DocumentController *>();
        controller->createVariable(ElementKind::Variable, QPointF());
        writeRecovery();
        QTimer::singleShot(0, &window, []() {
            auto *message = qobject_cast<QMessageBox *>(QApplication::activeModalWidget());
            if (message)
                message->button(QMessageBox::Cancel)->click();
        });
        QVERIFY(!window.close());
        QVERIFY(QFile::exists(path));

        QTimer::singleShot(0, &window, []() {
            auto *message = qobject_cast<QMessageBox *>(QApplication::activeModalWidget());
            if (message)
                message->button(QMessageBox::Discard)->click();
        });
        QVERIFY(window.close());
        QVERIFY(!QFile::exists(path));
    }

    {
        MainWindow window;
        writeRecovery();
        QVERIFY(window.close());
        QVERIFY(!QFile::exists(path));
    }
    QFile::remove(path);
    QStandardPaths::setTestModeEnabled(false);
}

void TestEditor::statusIndicators()
{
    MainWindow window;
    auto *view = window.findChild<DiagramView *>();
    auto *zoom = window.findChild<QToolButton *>(QStringLiteral("zoomIndicator"));
    QVERIFY(view && zoom);
    QVERIFY(!window.findChild<QToolButton *>(QStringLiteral("viewLevelIndicator")));
    QVERIFY(!window.findChild<QMenu *>(QStringLiteral("viewLevelMenu")));
    QCOMPARE(zoom->text(), QStringLiteral("Zoom: 100%"));

    view->zoomIn();
    QCOMPARE(zoom->text(), QStringLiteral("Zoom: %1%").arg(qRound(view->zoomFactor() * 100.0)));
    view->resetZoom();
    QCOMPARE(zoom->text(), QStringLiteral("Zoom: 100%"));

    auto *zoomSpin = window.findChild<QSpinBox *>(QStringLiteral("zoomSpinBox"));
    QVERIFY(zoomSpin);
    zoomSpin->setValue(200);
    QCOMPARE(qRound(view->zoomFactor() * 100.0), 200);
    QCOMPARE(zoom->text(), QStringLiteral("Zoom: 200%"));
    view->setZoomFactor(0.5);
    QCOMPARE(zoom->text(), QStringLiteral("Zoom: 50%"));
}

void TestEditor::layerVisibility()
{
    DocumentController controller;
    DiagramScene scene(&controller);
    const EntityId stock = controller.createVariable(ElementKind::Stock, QPointF(0.0, 0.0));
    const EntityId auxiliary = controller.createVariable(ElementKind::Variable, QPointF(300.0, 0.0));
    const EntityId connector = controller.createConnector(stock, auxiliary);
    QVERIFY(connector != 0);
    DiagramItem *stockItem = scene.item(stock);
    DiagramItem *auxItem = scene.item(auxiliary);
    DiagramItem *arrowItem = scene.item(connector);
    QVERIFY(stockItem && auxItem && arrowItem);
    QVERIFY(stockItem->isVisible() && auxItem->isVisible() && arrowItem->isVisible());

    const LayerId auxiliaryLayer = controller.createLayer(QStringLiteral("Auxiliary"));
    controller.setElementsLayer({auxiliary}, auxiliaryLayer);
    controller.setLayerState(auxiliaryLayer, false, true, false);
    QVERIFY(stockItem->isVisible());
    QVERIFY(!auxItem->isVisible());
    QVERIFY(!arrowItem->isVisible());
    controller.setLayerState(auxiliaryLayer, true, true, false);
    QVERIFY(auxItem->isVisible());
    QVERIFY(arrowItem->isVisible());

    const LayerId stockLayer = controller.createLayer(QStringLiteral("Stock"));
    controller.setElementsLayer({stock}, stockLayer);
    stockItem->setSelected(true);
    controller.setLayerState(stockLayer, false, true, false);
    QVERIFY(!stockItem->isVisible());
    QVERIFY(!stockItem->isSelected());
    QVERIFY(!arrowItem->isVisible());
    controller.undoStack().undo();
    QVERIFY(stockItem->isVisible());
    QVERIFY(arrowItem->isVisible());
    controller.undoStack().redo();
    QVERIFY(!stockItem->isVisible());
    controller.setLayerState(stockLayer, true, true, false);

    controller.setLayerState(auxiliaryLayer, true, false, false);
    auxItem->setSelected(true);
    QVERIFY(!auxItem->isSelected());
    arrowItem->setSelected(true);
    QVERIFY(!arrowItem->isSelected());
    controller.setLayerState(auxiliaryLayer, true, true, true);
    QVERIFY(!auxItem->flags().testFlag(QGraphicsItem::ItemIsMovable));
    QVERIFY(!controller.canEditFromCanvas(auxiliary));
    controller.setLayerState(auxiliaryLayer, true, true, false);
    QVERIFY(auxItem->flags().testFlag(QGraphicsItem::ItemIsMovable));
}

void TestEditor::layerMenus()
{
    MainWindow window;
    auto *scene = window.findChild<DiagramScene *>();
    auto *layerDock = window.findChild<QDockWidget *>(QStringLiteral("layerDock"));
    auto *list = window.findChild<QListWidget *>(QStringLiteral("layerList"));
    auto *add = window.findChild<QToolButton *>(QStringLiteral("addLayerButton"));
    auto *lockAction = window.findChild<QAction *>(QStringLiteral("lockAction"));
    QVERIFY(scene && layerDock && list && add && lockAction);
    QVERIFY(!window.findChild<QMenu *>(QStringLiteral("hideLevelMenu")));
    QVERIFY(!window.findChild<QMenu *>(QStringLiteral("exactLevelMenu")));
    QVERIFY(!window.findChild<QMenu *>(QStringLiteral("viewLevelMenu")));
    QCOMPARE(list->count(), 1);

    const EntityId variable = scene->createElementAt(ElementKind::Variable, QPointF());
    DiagramItem *item = scene->item(variable);
    QVERIFY(item);
    add->click();
    QCOMPARE(list->count(), 2);
    const EntityId second = scene->createElementAt(ElementKind::Variable, QPointF(100.0, 0.0));
    DiagramItem *secondItem = scene->item(second);
    QVERIFY(secondItem);
    QListWidgetItem *active = list->currentItem();
    QVERIFY(active);
    auto *visible = list->itemWidget(active)->findChild<QToolButton *>(QStringLiteral("layerVisibleButton"));
    QVERIFY(visible);
    visible->click();
    QVERIFY(!secondItem->isVisible());
    visible->click();
    QVERIFY(secondItem->isVisible());

    lockAction->trigger();
    QVERIFY(!add->isEnabled());
    lockAction->trigger();
    QVERIFY(add->isEnabled());
}

void TestEditor::menuOrganization()
{
    MainWindow window;
    QAction *select = window.findChild<QAction *>(QStringLiteral("selectAction"));
    QAction *cancel = window.findChild<QAction *>(QStringLiteral("cancelAction"));
    QVERIFY(select && cancel);
    QCOMPARE(select->shortcut(), QKeySequence());
    QCOMPARE(cancel->shortcut(), QKeySequence());
    QStringList titles;
    for (QAction *action : window.menuBar()->actions())
        titles.push_back(action->text());
    QCOMPARE(titles, QStringList({QStringLiteral("&File"), QStringLiteral("&Edit"), QStringLiteral("&View"),
        QStringLiteral("&Model"), QStringLiteral("&Simulation"), QStringLiteral("&Tools"), QStringLiteral("&Help")}));

    QMenu *editMenu = nullptr;
    for (QAction *action : window.menuBar()->actions()) {
        if (action->text() == QStringLiteral("&Edit"))
            editMenu = action->menu();
    }
    QVERIFY(editMenu);
    QMenu *routing = nullptr;
    QMenu *layout = nullptr;
    QStringList editTitles;
    for (QAction *action : editMenu->actions()) {
        editTitles.push_back(action->text());
        if (action->text() == QStringLiteral("&Routing"))
            routing = action->menu();
        if (action->text() == QStringLiteral("Layout"))
            layout = action->menu();
    }
    QVERIFY(routing && layout);
    QVERIFY(!editTitles.contains(QStringLiteral("Variable")));
    QVERIFY(!editTitles.contains(QStringLiteral("Stock")));
    QVERIFY(!editTitles.contains(QStringLiteral("Arrow")));
    QVERIFY(!editTitles.contains(QStringLiteral("Formula editor...")));
    QVERIFY(!editTitles.contains(QStringLiteral("Display properties...")));
    QVERIFY(!editTitles.contains(QStringLiteral("Hide to Level")));
    QVERIFY(!editTitles.contains(QStringLiteral("Only Appear on Level")));
    const int selectAllIndex = editTitles.indexOf(QStringLiteral("Select all"));
    const int cutIndex = editTitles.indexOf(QStringLiteral("Cut"));
    QVERIFY(selectAllIndex > 0 && cutIndex > selectAllIndex);
    QVERIFY(editTitles.indexOf(QStringLiteral("Layout")) > cutIndex);
    QVERIFY(editTitles.indexOf(QStringLiteral("&Routing")) > editTitles.indexOf(QStringLiteral("Layout")));

    QStringList routeTitles;
    for (QAction *action : routing->actions())
        routeTitles.push_back(action->text());
    QVERIFY(routeTitles.contains(QStringLiteral("Straight")));
    QVERIFY(routeTitles.contains(QStringLiteral("Orthogonal")));
    QVERIFY(routeTitles.contains(QStringLiteral("Bezier")));
    QVERIFY(routeTitles.contains(QStringLiteral("Reroute all")));
    QStringList layoutTitles;
    for (QAction *action : layout->actions())
        layoutTitles.push_back(action->text());
    QVERIFY(layoutTitles.contains(QStringLiteral("Align left")));
    QVERIFY(layoutTitles.contains(QStringLiteral("Distribute horizontally")));

    QMenu *viewMenu = nullptr;
    for (QAction *action : window.menuBar()->actions()) {
        if (action->text() == QStringLiteral("&View"))
            viewMenu = action->menu();
    }
    QVERIFY(viewMenu);
    QVERIFY(viewMenu->actions().size() > 2);
    QCOMPARE(viewMenu->actions().at(0)->text(), QStringLiteral("Panels"));
    QCOMPARE(viewMenu->actions().at(1)->text(), QStringLiteral("Toolbars"));

    QMenu *simulationMenu = nullptr;
    for (QAction *action : window.menuBar()->actions()) {
        if (action->text() == QStringLiteral("&Simulation"))
            simulationMenu = action->menu();
    }
    QVERIFY(simulationMenu);
    QStringList simulationTitles;
    for (QAction *action : simulationMenu->actions())
        simulationTitles.push_back(action->text());
    QCOMPARE(simulationTitles, QStringList({QStringLiteral("Run"), QStringLiteral("Cancel"),
        QStringLiteral("Live simulation"), QStringLiteral("Take snapshot"), QStringLiteral("Interactive simulation"),
        QStringLiteral("Assertion Checking"), QStringLiteral("Sensitivity to all..."),
        QStringLiteral("Monte Carlo..."), QStringLiteral("Graph"), QStringLiteral("Table"), QStringLiteral("Causes Strip"), QStringLiteral("Compare Parameters"),
        QStringLiteral("Manage Runs..."), QStringLiteral("Simulation settings"), QStringLiteral("Lock model")}));
    QVERIFY(!simulationTitles.contains(QStringLiteral("Canvas Chart")));

    auto *panels = window.findChild<QMenu *>(QStringLiteral("panelsMenu"));
    auto *toolbars = window.findChild<QMenu *>(QStringLiteral("toolbarsMenu"));
    QVERIFY(panels && toolbars);
    QCOMPARE(panels->actions().size(), 3);
    QCOMPARE(toolbars->actions().size(), 4);

    auto *modelDock = window.findChild<QDockWidget *>(QStringLiteral("modelDock"));
    auto *layerDock = window.findChild<QDockWidget *>(QStringLiteral("layerDock"));
    auto *resultsDock = window.findChild<QDockWidget *>(QStringLiteral("layerDock"));
    QVERIFY(modelDock && layerDock && resultsDock);
    QAction *modelPanelAction = nullptr;
    QAction *resultsAction = nullptr;
    for (QAction *action : panels->actions()) {
        if (action->text() == QStringLiteral("Model"))
            modelPanelAction = action;
        if (action->text() == QStringLiteral("Run results"))
            resultsAction = action;
    }
    QVERIFY(modelPanelAction && !resultsAction);
    window.show();
    QVERIFY(QTest::qWaitForWindowExposed(&window));
    QVERIFY(modelPanelAction->isChecked());
    modelPanelAction->trigger();
    QVERIFY(modelDock->isHidden());
    QVERIFY(!modelPanelAction->isChecked());
    modelPanelAction->trigger();
    QVERIFY(!modelDock->isHidden());
    QVERIFY(modelPanelAction->isChecked());

    auto *editToolBar = window.findChild<QToolBar *>(QStringLiteral("editToolBar"));
    QVERIFY(editToolBar);
    QAction *editToolBarAction = nullptr;
    for (QAction *action : toolbars->actions()) {
        if (action->text() == QStringLiteral("Edit"))
            editToolBarAction = action;
    }
    QVERIFY(editToolBarAction);
    editToolBarAction->trigger();
    QVERIFY(editToolBar->isHidden());
    editToolBarAction->trigger();
    QVERIFY(!editToolBar->isHidden());

    auto *checkModel = window.findChild<QAction *>(QStringLiteral("checkModelAction"));
    auto *unitsCheck = window.findChild<QAction *>(QStringLiteral("unitsCheckAction"));
    auto *issuesDock = window.findChild<QDockWidget *>(QStringLiteral("issuesDock"));
    QVERIFY(checkModel && unitsCheck && issuesDock);
    QVERIFY(checkModel->isEnabled());
    QVERIFY(unitsCheck->isEnabled());
    issuesDock->hide();
    checkModel->trigger();
    QVERIFY(!issuesDock->isHidden());
}

void TestEditor::windowLayoutPersistence()
{
    QTemporaryDir directory;
    QVERIFY(directory.isValid());
    QSettings::setDefaultFormat(QSettings::IniFormat);
    QSettings::setPath(QSettings::IniFormat, QSettings::UserScope, directory.path());
    QCoreApplication::setOrganizationName(QStringLiteral("QDSTest"));
    QCoreApplication::setApplicationName(QStringLiteral("WindowLayout"));

    MainWindow window;
    QCOMPARE(window.corner(Qt::BottomLeftCorner), Qt::LeftDockWidgetArea);
    QCOMPARE(window.corner(Qt::BottomRightCorner), Qt::RightDockWidgetArea);
    window.show();
    QVERIFY(QTest::qWaitForWindowExposed(&window));
    window.resize(977, 633);
    window.move(41, 61);
    auto *modelDock = window.findChild<QDockWidget *>(QStringLiteral("modelDock"));
    auto *layerDock = window.findChild<QDockWidget *>(QStringLiteral("layerDock"));
    auto *issuesDock = window.findChild<QDockWidget *>(QStringLiteral("issuesDock"));
    auto *resultsDock = window.findChild<QDockWidget *>(QStringLiteral("layerDock"));
    QVERIFY(modelDock && layerDock && issuesDock && resultsDock);
    QCOMPARE(window.dockWidgetArea(modelDock), Qt::RightDockWidgetArea);
    QCOMPARE(window.dockWidgetArea(layerDock), Qt::RightDockWidgetArea);
    QVERIFY(modelDock->mapToGlobal(QPoint(0, 0)).y() < layerDock->mapToGlobal(QPoint(0, 0)).y());
    modelDock->hide();
    issuesDock->setFloating(true);
    window.addDockWidget(Qt::RightDockWidgetArea, resultsDock);
    resultsDock->show();
    const QList<QDockWidget *> docks = window.findChildren<QDockWidget *>();
    for (const QDockWidget *dock : docks)
        QVERIFY(!dock->objectName().isEmpty());
    const QSize expectedSize = window.size();
    QVERIFY(window.close());

    QSettings settings;
    QVERIFY(!settings.value(QStringLiteral("mainWindow/geometry")).toByteArray().isEmpty());
    QVERIFY(!settings.value(QStringLiteral("mainWindow/state")).toByteArray().isEmpty());

    MainWindow restored;
    QCOMPARE(restored.size(), expectedSize);
    QCOMPARE(restored.corner(Qt::BottomLeftCorner), Qt::LeftDockWidgetArea);
    QCOMPARE(restored.corner(Qt::BottomRightCorner), Qt::RightDockWidgetArea);
    auto *restoredModel = restored.findChild<QDockWidget *>(QStringLiteral("modelDock"));
    auto *restoredIssues = restored.findChild<QDockWidget *>(QStringLiteral("issuesDock"));
    QVERIFY(restoredModel && restoredIssues);
    QVERIFY(restoredModel->isHidden());
    QVERIFY(restoredIssues->isFloating());
    auto *restoredResults = restored.findChild<QDockWidget *>(QStringLiteral("layerDock"));
    QVERIFY(restoredResults);
    QVERIFY(!restoredResults->isHidden());
    QCOMPARE(restored.dockWidgetArea(restoredResults), Qt::RightDockWidgetArea);
}

void TestEditor::simplifiedChineseTranslation()
{
    Q_INIT_RESOURCE(i18n);
    QTranslator translator;
    QVERIFY(translator.load(QStringLiteral(":/i18n/ZhiChangSim_zh_CN.qm")));
    QApplication::installTranslator(&translator);
    MainWindow window;
    QVERIFY(window.windowTitle().startsWith(QStringLiteral("\u672A\u547D\u540D ")));
    const QList<QAction *> menus = window.menuBar()->actions();
    QCOMPARE(menus.size(), 7);
    QCOMPARE(menus[0]->text(), QStringLiteral("\u6587\u4EF6(&F)"));
    QCOMPARE(menus[1]->text(), QStringLiteral("\u7F16\u8F91(&E)"));
    QCOMPARE(menus[2]->text(), QStringLiteral("\u89C6\u56FE(&V)"));
    QCOMPARE(menus[3]->text(), QStringLiteral("\u6A21\u578B(&M)"));
    QCOMPARE(menus[4]->text(), QStringLiteral("\u6A21\u62DF(&S)"));
    QCOMPARE(menus[5]->text(), QStringLiteral("\u5DE5\u5177(&T)"));
    QCOMPARE(menus[6]->text(), QStringLiteral("\u5E2E\u52A9(&H)"));
    QCOMPARE(window.findChild<QAction *>(QStringLiteral("aboutAction"))->text(),
        QStringLiteral("\u5173\u4E8E\u77E5\u5E38\u4EFF\u771F..."));
    QCOMPARE(window.findChild<QAction *>(QStringLiteral("userGuideAction"))->text(),
        QStringLiteral("\u7528\u6237\u6307\u5357"));
    QCOMPARE(window.findChild<QAction *>(QStringLiteral("modelingReferenceAction"))->text(),
        QStringLiteral("\u5EFA\u6A21\u8BED\u8A00\u53C2\u8003"));
    AboutDialog aboutDialog(&window);
    QCOMPARE(aboutDialog.findChild<QLabel *>(QStringLiteral("aboutTitleLabel"))->text(),
        QStringLiteral("\u77E5\u5E38\u4EFF\u771F"));
    QCOMPARE(window.findChild<QAction *>(QStringLiteral("appSettingsAction"))->text(), QStringLiteral("\u8BBE\u7F6E..."));
    bool hasStock = false;
    bool hasVariable = false;
    for (QAction *action : window.findChildren<QAction *>()) {
        hasStock = hasStock || action->text() == QStringLiteral("\u5B58\u91CF");
        hasVariable = hasVariable || action->text() == QStringLiteral("\u53D8\u91CF");
    }
    QVERIFY(hasStock && hasVariable);
    QCOMPARE(window.findChild<QAction *>(QStringLiteral("graphAction"))->text(), QStringLiteral("\u6298\u7EBF\u56FE"));
    QCOMPARE(window.findChild<QAction *>(QStringLiteral("tableAction"))->text(), QStringLiteral("\u8868\u683C"));
    auto *resultsDock = window.findChild<QDialog *>(QStringLiteral("runResultsDialog"));
    auto *results = window.findChild<SimulationResultsWidget *>();
    QVERIFY(resultsDock && results);
    QCOMPARE(resultsDock->windowTitle(), QStringLiteral("\u8FD0\u884C\u7ED3\u679C"));
    QCOMPARE(results->findChild<QLabel *>(QStringLiteral("runStatusLabel"))->text(),
             QStringLiteral("\u5C1A\u65E0\u5DF2\u5B8C\u6210\u7684\u8FD0\u884C"));
    auto *table = results->findChild<SeriesTable *>(QStringLiteral("resultsTable"));
    QCOMPARE(table->horizontalHeaderItem(0)->text(), QStringLiteral("\u65F6\u95F4"));
    SettingsDialog settingsDialog;
    settingsDialog.addPage(new AppearanceSettingsPage);
    QCOMPARE(settingsDialog.windowTitle(), QStringLiteral("\u8BBE\u7F6E"));
    QCOMPARE(settingsDialog.findChild<QListWidget *>(QStringLiteral("settingsPageList"))->item(0)->text(),
        QStringLiteral("\u5916\u89C2"));
    QCOMPARE(UnitCatalog::displayName("N"), QStringLiteral("\u725b\u987f"));
    QCOMPARE(UnitCatalog::displayName("J"), QStringLiteral("\u7126\u8033"));
    window.findChild<QAction *>(QStringLiteral("checkModelAction"))->trigger();
    QCOMPARE(window.statusBar()->currentMessage(),
        QStringLiteral("\u6A21\u578B\u68C0\u67E5\u5B8C\u6210\uFF1A\u672A\u53D1\u73B0\u95EE\u9898\u3002"));
    window.findChild<QAction *>(QStringLiteral("unitsCheckAction"))->trigger();
    QCOMPARE(window.statusBar()->currentMessage(),
        QStringLiteral("\u5355\u4F4D\u68C0\u67E5\u5B8C\u6210\uFF1A\u672A\u53D1\u73B0\u95EE\u9898\u3002"));
    QCOMPARE(window.findChild<QAction *>(QStringLiteral("loopAnalysisAction"))->text(),
        QStringLiteral("\u56DE\u8DEF\u5206\u6790"));
    DocumentController loopController;
    LoopAnalysisDialog loopDialog(&loopController, 0);
    QCOMPARE(loopDialog.windowTitle(), QStringLiteral("\u56DE\u8DEF\u5206\u6790"));
    QCOMPARE(loopDialog.findChild<QComboBox *>(QStringLiteral("loopScope"))->itemText(0),
        QStringLiteral("\u5168\u90E8\u53D8\u91CF"));
    QCOMPARE(loopDialog.findChild<QComboBox *>(QStringLiteral("loopSource"))->itemText(1), QStringLiteral("\u8349\u56FE"));
    QCOMPARE(loopDialog.findChild<QLabel *>(QStringLiteral("loopStatusLabel"))->text(),
        QStringLiteral("\u8349\u56FE\u4E2D\u672A\u627E\u5230\u56DE\u8DEF\u3002"));
    AssertionEditorDialog assertionDialog(nullptr, QString());
    QStringList assertionLabels;
    for (QLabel *label : assertionDialog.findChildren<QLabel *>())
        assertionLabels.push_back(label->text());
    QVERIFY(assertionLabels.contains(QStringLiteral("\u65ad\u8a00\u540e\u4ef6")));
    QCOMPARE(assertionDialog.findChild<EquationEditor *>(QStringLiteral("assertionPrecondition"))->toolTip(),
        QStringLiteral("\u53ef\u9009\u6807\u91cf\u6761\u4ef6\u3002\u7559\u7a7a\u5219\u5728\u6bcf\u4e2a\u79ef\u5206\u70b9\u68c0\u67e5\u6240\u6709\u65ad\u8a00\u540e\u4ef6\u3002"));
    QCOMPARE(assertionDialog.findChild<QListWidget *>(QStringLiteral("assertionConsequences"))->toolTip(),
        QStringLiteral("\u524d\u7f6e\u6761\u4ef6\u4e3a\u771f\u65f6\uff0c\u6240\u6709\u65ad\u8a00\u540e\u4ef6\u90fd\u5fc5\u987b\u4e3a\u975e\u96f6\u503c\u3002"));
    QCOMPARE(assertionDialog.findChild<QPushButton *>(QStringLiteral("addConsequenceButton"))->toolTip(),
        QStringLiteral("\u6dfb\u52a0\u65ad\u8a00\u540e\u4ef6\u3002"));
    QCOMPARE(assertionDialog.findChild<QPushButton *>(QStringLiteral("removeConsequenceButton"))->toolTip(),
        QStringLiteral("\u79fb\u9664\u6240\u9009\u65ad\u8a00\u540e\u4ef6\u3002\u81f3\u5c11\u4fdd\u7559\u4e00\u4e2a\u65ad\u8a00\u540e\u4ef6\u3002"));
    QCOMPARE(QCoreApplication::translate("Simulation", "Assertion failed at time %1 (step %2): %3"),
        QStringLiteral("\u65ad\u8a00\u5728\u65f6\u95f4 %1\uff08\u6b65 %2\uff09\u5931\u8d25\uff1a%3"));
    QCOMPARE(QCoreApplication::translate("Simulation", "value %1 is below minimum %2"),
        QStringLiteral("\u5f53\u524d\u503c %1 \u4f4e\u4e8e\u4e0b\u9650 %2"));
    QCOMPARE(QCoreApplication::translate("Simulation", "value %1 is above maximum %2"),
        QStringLiteral("\u5f53\u524d\u503c %1 \u9ad8\u4e8e\u4e0a\u9650 %2"));
    QApplication::removeTranslator(&translator);

    QFile source(QStringLiteral(QDS_ZH_CN_TS_PATH));
    QVERIFY(source.open(QIODevice::ReadOnly));
    QVERIFY(!source.readAll().contains("type=\"unfinished\""));
}

QObject *createTestEditor()
{
    return new TestEditor;
}
#include "TestEditor.moc"
