#include "MainWindow.h"

#include "AboutDialog.h"
#include "AppSettings.h"
#include "AppVersion.h"
#include "AppearanceSettingsPage.h"
#include "CanvasChartWidget.h"
#include "ChartItem.h"
#include "DiagramItems.h"
#include "DefinitionEditorDialogs.h"
#include "DiagramView.h"
#include "DocumentController.h"
#include "Documentation.h"
#include "ElementPropertyDialogs.h"
#include "EditingSettingsPage.h"
#include "ModelPanel.h"
#include "LayerPanel.h"
#include "MonteCarloDialog.h"
#include "CausalAnalysisDialog.h"
#include "CausalChainDialog.h"
#include "LoopAnalysisDialog.h"
#include "SimulationController.h"
#include "SimulationResultsWidget.h"
#include "SimulationIntegrationPage.h"
#include "SimulationInteractivePage.h"
#include "SimulationParametersPage.h"
#include "SimulationRandomPage.h"
#include "SimulationResultsPage.h"
#include "RunManagerDialog.h"
#include "ModelParameterControl.h"
#include "SliderGroupWidget.h"
#include "SimulationTimeBoundsPage.h"
#include "SensitivityDialog.h"
#include "SessionSettingsPage.h"
#include "TimeSeriesChartWidget.h"
#include <io/DocumentFile.h>
#include <io/XmileFile.h>
#include <core/Validation.h>
#include <core/UnitAnalysis.h>

#include <QAction>
#include <QActionGroup>
#include <QApplication>
#include <QClipboard>
#include <QCloseEvent>
#include <QComboBox>
#include <QDir>
#include <QDialog>
#include <QDockWidget>
#include <QDragEnterEvent>
#include <QDropEvent>
#include <QFileDialog>
#include <QFileInfo>
#include <QGraphicsProxyWidget>
#include <QGuiApplication>
#include <QIcon>
#include <QImage>
#include <QInputDialog>
#include <QKeySequence>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QMenu>
#include <QMenuBar>
#include <QMessageBox>
#include <QMimeData>
#include <QScrollBar>
#include <QScreen>
#include <QSettings>
#include <QSignalBlocker>
#include <QStandardPaths>
#include <QStatusBar>
#include <QSpinBox>
#include <QTabBar>
#include <QToolButton>
#include <QWidgetAction>
#include <QTimer>
#include <QToolBar>
#include <QVBoxLayout>
#include <QUrl>

#include <algorithm>
#include <limits>

namespace {

QPoint clampedDialogPosition(QPoint point, const QRect &available, int right, int bottom)
{
    point.setX(qBound(available.left(), point.x(), right));
    point.setY(qBound(available.top(), point.y(), bottom));
    return point;
}

ClipboardData clipboard;

QIcon actionIcon(const char *name)
{
    return QIcon(QStringLiteral(":/icons/") + QLatin1String(name) + QStringLiteral(".svg"));
}

QString diagnosticSentence(QString message)
{
    if (!message.isEmpty() && !message.endsWith(QChar('.')) && !message.endsWith(QChar('!'))
        && !message.endsWith(QChar('?')))
        message.append(QChar('.'));
    return message;
}

const qds::core::ModelElement *issueElement(const qds::core::Document &document, const qds::core::ModelIssue &issue)
{
    return issue.elementNameKey.isEmpty() ? nullptr : document.findByNameKey(issue.elementNameKey);
}

qds::core::EntityId issueEntityId(const qds::core::Document &document, const qds::core::ModelIssue &issue)
{
    const qds::core::ModelElement *element = issueElement(document, issue);
    return element ? element->id() : 0;
}

QString issueText(const qds::core::Document &document, const qds::core::ModelIssue &issue)
{
    const auto *element = issueElement(document, issue);
    const QString name = !issue.symbolName.isEmpty() ? issue.symbolName
        : element ? element->displayName() : QCoreApplication::translate("MainWindow", "Model");
    const QString severity = issue.severity == qds::core::IssueSeverity::Error
        ? QCoreApplication::translate("MainWindow", "Error")
        : issue.severity == qds::core::IssueSeverity::Warning
            ? QCoreApplication::translate("MainWindow", "Warning") : QCoreApplication::translate("MainWindow", "Note");
    return QCoreApplication::translate("MainWindow", "[%1] %2: %3")
        .arg(severity, name, diagnosticSentence(issue.message));
}

bool hasAssertionIssues(const qds::core::SimulationRun &run)
{
    return std::any_of(run.issues().begin(), run.issues().end(), [](const qds::core::ModelIssue &issue) {
        return issue.code.startsWith(QStringLiteral("assertion-"));
    });
}

bool hasSensitivitySelection(const DiagramScene &scene, const qds::core::Document &document)
{
    const QVector<qds::core::EntityId> selection = scene.selectedElementIds();
    return std::any_of(selection.begin(), selection.end(), [&document](qds::core::EntityId id) {
        return dynamic_cast<const qds::core::ModelElement *>(document.find(id)) != nullptr;
    });
}

bool isDocumentFileDrop(const QMimeData *mime)
{
    if (!mime->hasUrls() || mime->urls().size() != 1)
        return false;
    const QUrl url = mime->urls().front();
    if (!url.isLocalFile())
        return false;
    const QString suffix = QFileInfo(url.toLocalFile()).suffix();
    return suffix.compare(QStringLiteral("qds"), Qt::CaseInsensitive) == 0
        || suffix.compare(QStringLiteral("xmile"), Qt::CaseInsensitive) == 0
        || suffix.compare(QStringLiteral("xml"), Qt::CaseInsensitive) == 0
        || suffix.compare(QStringLiteral("mdl"), Qt::CaseInsensitive) == 0;
}

}

MainWindow::MainWindow(QWidget *parent)
    : QMainWindow(parent)
    , m_controller(new DocumentController(this))
    , m_simulation(new SimulationController(m_controller, this))
    , m_scene(new DiagramScene(m_controller, this))
    , m_view(new DiagramView(m_scene, this))
{
    Q_INIT_RESOURCE(icons);
    setAcceptDrops(true);
    setCorner(Qt::BottomLeftCorner, Qt::LeftDockWidgetArea);
    setCorner(Qt::BottomRightCorner, Qt::RightDockWidgetArea);
    createViewTabs();
    connect(m_view, &DiagramView::fileOpenRequested, this, [this](const QString &fileName) {
        if (maybeSave())
            openFile(fileName);
    });
    connect(m_view, &DiagramView::modelElementDropRequested, this,
        [this](qds::core::EntityId id, const QPointF &position) {
            if (m_editingLocked)
                return;
            if (!m_controller->addProjection(id, position))
                statusBar()->showMessage(tr("The element already exists or the active Layer does not allow this operation."), 5000);
        });
    createActions();
    createDockWidgets();
    applyAppearanceSettings(loadAppearanceSettings());

    connect(m_controller, &DocumentController::dirtyChanged, this, [this](bool dirty) {
        setDirty(dirty);
    });
    connect(m_controller, &DocumentController::canUndoChanged, this, [this](bool) {
        updateEditingControls();
    });
    connect(m_controller, &DocumentController::canRedoChanged, this, [this](bool) {
        updateEditingControls();
    });
    connect(m_controller, &DocumentController::documentChanged, this, &MainWindow::refreshValidation);
    connect(m_controller, &DocumentController::documentChanged, this, [this](const qds::core::ChangeNotification &notification) {
        m_scene->clearLinkHighlights();
        if (notification.documentReset) {
            m_sceneViewId = 0;
            m_viewWorkspaces.clear();
            m_viewSelections.clear();
            m_chartSessions.clear();
            if (m_causalAnalysisDialog)
                m_causalAnalysisDialog->close();
            if (m_causalChainDialog)
                m_causalChainDialog->close();
            if (m_loopAnalysisDialog)
                m_loopAnalysisDialog->close();
            if (m_monteCarloDialog)
                m_monteCarloDialog->close();
        }
        const auto elementCount = std::distance(m_controller->document().model().elements().begin(),
            m_controller->document().model().elements().end());
        m_causalChainAction->setEnabled(elementCount >= 2);
        m_loopAnalysisAction->setEnabled(elementCount > 0);
        if (notification.viewsChanged || notification.documentReset)
            refreshViewTabs();
        qds::core::EntityId chartTarget = 0;
        bool chartAdded = false;
        for (qds::core::EntityId id : notification.added) {
            const qds::core::DocumentElement *element = m_controller->document().find(id);
            if (!element || element->kind() != qds::core::ElementKind::Chart)
                continue;
            chartAdded = true;
            if (chartTarget != 0) {
                chartTarget = 0;
                break;
            }
            chartTarget = id;
        }
        reconcileChartSessions();
        if (notification.documentReset)
            refreshCanvasChartWidgets();
        else if (chartAdded)
            refreshCanvasChartWidgets(chartTarget);
    });
    connect(m_controller, &DocumentController::activeViewChanged, this, &MainWindow::switchActiveView);
    connect(m_controller, &DocumentController::viewDuplicated, this, &MainWindow::duplicateViewWorkspace);
    connect(m_simulation, &SimulationController::statusChanged, this,
        [this](SimulationSessionStatus status) {
            QString text;
            switch (status) {
            case SimulationSessionStatus::Idle: text = tr("Ready"); break;
            case SimulationSessionStatus::Compiling: text = tr("Compiling"); break;
            case SimulationSessionStatus::Running: text = tr("Running"); break;
            case SimulationSessionStatus::Cancelling: text = tr("Cancelling"); break;
            case SimulationSessionStatus::Completed: text = tr("Completed"); break;
            case SimulationSessionStatus::Cancelled: text = tr("Cancelled"); break;
            case SimulationSessionStatus::Failed: text = tr("Failed"); break;
            }
            statusBar()->showMessage(text, 5000);
        });
    connect(m_simulation, &SimulationController::busyChanged, this, [this](bool busy) {
        if (busy)
            setEditingLocked(true);
        updateSimulationControls();
    });
    connect(m_simulation, &SimulationController::runTerminated, this,
        [this](const std::shared_ptr<const qds::core::SimulationRun> &run) {
            if (m_assertionIssuesVisible && !hasAssertionIssues(*run))
                updateIssueList({});
            if (run->status() == qds::core::SimulationRunStatus::Completed) {
                statusBar()->showMessage(tr("Completed %1: %2 samples")
                    .arg(m_simulation->lastRunName()).arg(run->times().size()), 10000);
            }
        });
    connect(m_simulation, &SimulationController::sensitivityTerminated, this,
        [this](const std::shared_ptr<const qds::core::SensitivityResult> &result) {
            if (m_sensitivityDialog)
                m_sensitivityDialog->showResult(result);
        });
    connect(m_simulation, &SimulationController::compilationFailed, this, &MainWindow::showCompilationIssues);
    connect(m_simulation, &SimulationController::assertionIssuesDetected, this, &MainWindow::presentAssertionIssues);
    connect(m_simulation, &SimulationController::errorOccurred, this, [this](const QString &message) {
        statusBar()->showMessage(message, 10000);
    });
    connect(m_scene, &DiagramScene::editingFinished, this, [this]() {
        if (m_scene->tool() != DiagramScene::Tool::Select)
            return;
        setTool(DiagramScene::Tool::Select);
        m_selectAction->setChecked(true);
    });
    connect(m_scene, &DiagramScene::formulaEditorRequested, this, &MainWindow::editFormula);
    connect(m_scene, &DiagramScene::displayPropertiesRequested, this, &MainWindow::editDisplayProperties);
    connect(m_scene, &DiagramScene::editingLockRequested, this, &MainWindow::setEditingLocked);
    connect(m_scene, &DiagramScene::interactiveValueEdited, this, [this](qds::core::EntityId id, double value) {
        const auto issue = m_simulation->setInteractiveCurrentValue(id, value);
        if (issue)
            statusBar()->showMessage(issue->message, 5000);
    });
    connect(m_scene, &DiagramScene::interactiveHoldChanged, this, [this](qds::core::EntityId id, bool held) {
        const auto issue = held ? m_simulation->holdInteractiveCurrentValue(id)
            : m_simulation->unholdInteractiveCurrentValue(id);
        if (issue)
            statusBar()->showMessage(issue->message, 5000);
    });
    connect(m_scene, &QGraphicsScene::selectionChanged, this, &MainWindow::updateEditingControls);

    QSettings settings;
    const QStringList recent = settings.value(QStringLiteral("recentFiles")).toStringList();
    for (int index = recent.size() - 1; index >= 0; --index)
        m_recentFiles.add(recent[index]);
    updateRecentFiles();
    m_autoSaveEnabled = loadAppearanceSettings().autoSaveEnabled;
    m_autoSaveTimer = new QTimer(this);
    m_autoSaveTimer->setObjectName(QStringLiteral("autoSaveTimer"));
    connect(m_autoSaveTimer, &QTimer::timeout, this, &MainWindow::autoSave);
    if (m_autoSaveEnabled)
        m_autoSaveTimer->start(10000);

    setCurrentFile(QString(), nextUntitledTitle());
    statusBar()->showMessage(tr("Drag elements with Select; zoom with the mouse wheel"), 5000);

    m_zoomIndicator = new QToolButton(this);
    m_zoomIndicator->setObjectName(QStringLiteral("zoomIndicator"));
    m_zoomIndicator->setAutoRaise(true);
    m_zoomIndicator->setPopupMode(QToolButton::InstantPopup);
    auto *zoomMenu = new QMenu(m_zoomIndicator);
    auto *zoomSpin = new QSpinBox(zoomMenu);
    zoomSpin->setObjectName(QStringLiteral("zoomSpinBox"));
    zoomSpin->setRange(10, 500);
    zoomSpin->setSuffix(QStringLiteral("%"));
    auto *zoomSpinAction = new QWidgetAction(zoomMenu);
    zoomSpinAction->setDefaultWidget(zoomSpin);
    zoomMenu->addAction(zoomSpinAction);
    m_zoomIndicator->setMenu(zoomMenu);
    connect(zoomMenu, &QMenu::aboutToShow, this, [this, zoomSpin]() {
        const QSignalBlocker blocker(zoomSpin);
        zoomSpin->setValue(qRound(m_view->zoomFactor() * 100.0));
    });
    connect(zoomSpin, QOverload<int>::of(&QSpinBox::valueChanged), this, [this](int percent) {
        m_view->setZoomFactor(percent / 100.0);
    });
    statusBar()->addPermanentWidget(m_zoomIndicator);

    connect(m_view, &DiagramView::viewportChanged, this, &MainWindow::updateStatusIndicators);
    updateStatusIndicators();
    resize(1200, 800);
    restoreWindowLayout();
}

MainWindow::~MainWindow()
{
    if (m_controller) {
        disconnect(m_controller, nullptr, this, nullptr);
        disconnect(m_controller, nullptr, this, nullptr);
    }
    if (m_simulation) {
        disconnect(m_simulation, nullptr, this, nullptr);
        m_simulation->reset();
    }
}

void MainWindow::createViewTabs()
{
    auto *central = new QWidget(this);
    auto *layout = new QVBoxLayout(central);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->setSpacing(0);
    m_viewTabs = new QTabBar(central);
    m_viewTabs->setObjectName(QStringLiteral("viewTabBar"));
    m_viewTabs->setExpanding(false);
    m_viewTabs->setUsesScrollButtons(true);
    m_viewTabs->setTabsClosable(false);
    m_viewTabs->setMovable(true);
    m_viewTabs->setContextMenuPolicy(Qt::CustomContextMenu);
    layout->addWidget(m_viewTabs);
    layout->addWidget(m_view);
    setCentralWidget(central);

    connect(m_viewTabs, &QTabBar::currentChanged, this, [this](int index) {
        if (index < 0)
            return;
        const qds::core::ViewId id = m_viewTabs->tabData(index).toULongLong();
        if (id != 0) {
            m_controller->setActiveViewId(id);
            return;
        }
        {
            const QSignalBlocker blocker(m_viewTabs);
            for (int tab = 0; tab < m_viewTabs->count(); ++tab) {
                if (m_viewTabs->tabData(tab).toULongLong() == m_controller->activeViewId()) {
                    m_viewTabs->setCurrentIndex(tab);
                    break;
                }
            }
        }
        m_controller->createView();
    });
    connect(m_viewTabs, &QTabBar::tabMoved, this, &MainWindow::moveViewTab);
    connect(m_viewTabs, &QTabBar::tabBarDoubleClicked, this, [this](int index) {
        if (index >= 0 && m_viewTabs->tabData(index).toULongLong() != 0)
            toggleCanvasMaximized();
    });
    connect(m_viewTabs, &QWidget::customContextMenuRequested, this, &MainWindow::showViewTabMenu);

    auto *next = new QAction(tr("Next View"), this);
    next->setObjectName(QStringLiteral("nextViewAction"));
    next->setShortcut(QKeySequence(Qt::CTRL | Qt::Key_Tab));
    connect(next, &QAction::triggered, this, [this]() { cycleView(1); });
    addAction(next);
    auto *previous = new QAction(tr("Previous View"), this);
    previous->setObjectName(QStringLiteral("previousViewAction"));
    previous->setShortcut(QKeySequence(Qt::CTRL | Qt::SHIFT | Qt::Key_Tab));
    connect(previous, &QAction::triggered, this, [this]() { cycleView(-1); });
    addAction(previous);

    m_newViewAction = new QAction(tr("New View"), this);
    m_newViewAction->setObjectName(QStringLiteral("newViewAction"));
    connect(m_newViewAction, &QAction::triggered, this, [this]() { m_controller->createView(); });
    m_duplicateViewAction = new QAction(tr("Duplicate View"), this);
    m_duplicateViewAction->setObjectName(QStringLiteral("duplicateViewAction"));
    connect(m_duplicateViewAction, &QAction::triggered, this, [this]() {
        m_controller->duplicateView(m_duplicateViewAction->data().toULongLong());
    });
    m_renameViewAction = new QAction(tr("Rename View"), this);
    m_renameViewAction->setObjectName(QStringLiteral("renameViewAction"));
    connect(m_renameViewAction, &QAction::triggered, this, [this]() {
        renameView(m_renameViewAction->data().toULongLong());
    });
    m_deleteViewAction = new QAction(tr("Delete View"), this);
    m_deleteViewAction->setObjectName(QStringLiteral("deleteViewAction"));
    connect(m_deleteViewAction, &QAction::triggered, this, [this]() {
        deleteView(m_deleteViewAction->data().toULongLong());
    });
    refreshViewTabs();
}

void MainWindow::refreshViewTabs()
{
    if (!m_viewTabs)
        return;
    const QSignalBlocker blocker(m_viewTabs);
    while (m_viewTabs->count() > 0)
        m_viewTabs->removeTab(0);
    int activeIndex = 0;
    const QVector<const qds::core::ViewDefinition *> views = m_controller->document().views();
    for (int index = 0; index < views.size(); ++index) {
        const qds::core::ViewDefinition &view = *views[index];
        const int tab = m_viewTabs->addTab(view.name());
        m_viewTabs->setTabData(tab, static_cast<qulonglong>(view.id()));
        m_viewTabs->setTabToolTip(tab, view.name());
        if (view.id() == m_controller->activeViewId())
            activeIndex = tab;
    }
    const int plus = m_viewTabs->addTab(QStringLiteral("+"));
    m_viewTabs->setTabData(plus, 0);
    m_viewTabs->setTabToolTip(plus, tr("New View"));
    m_viewTabs->setCurrentIndex(activeIndex);
    updateViewActions();
    updateEditingControls();
}

void MainWindow::switchActiveView(qds::core::ViewId id)
{
    const bool rebuildScene = m_sceneViewId != 0;
    if (rebuildScene) {
        m_viewSelections.insert(m_sceneViewId, m_scene->selectedElementIds());
        m_viewWorkspaces.insert(m_sceneViewId, captureViewWorkspace(m_sceneViewId));
    }
    m_sceneViewId = id;
    if (rebuildScene)
        m_scene->rebuildActiveView();
    refreshCanvasCharts();
    for (qds::core::EntityId selected : m_viewSelections.value(id)) {
        DiagramItem *item = m_scene->item(selected);
        if (item && item->isVisible() && (item->flags() & QGraphicsItem::ItemIsSelectable))
            item->setSelected(true);
    }
    restoreViewWorkspace(id);
    refreshViewTabs();
}

void MainWindow::showViewTabMenu(const QPoint &position)
{
    const int index = m_viewTabs->tabAt(position);
    if (index < 0)
        return;
    const qds::core::ViewId id = m_viewTabs->tabData(index).toULongLong();
    QMenu menu(m_viewTabs);
    menu.addAction(m_newViewAction);
    if (id != 0) {
        updateViewActions(id);
        menu.addAction(m_duplicateViewAction);
        menu.addAction(m_renameViewAction);
        menu.addAction(m_deleteViewAction);
    }
    menu.exec(m_viewTabs->mapToGlobal(position));
    updateViewActions();
}

void MainWindow::renameView(qds::core::ViewId id)
{
    const QVector<const qds::core::ViewDefinition *> views = m_controller->document().views();
    int index = -1;
    for (int current = 0; current < views.size(); ++current) {
        if (views[current]->id() == id)
            index = current;
    }
    if (index < 0)
        return;
    bool accepted = false;
    const QString name = QInputDialog::getText(this, tr("Rename View"), tr("View name:"),
        QLineEdit::Normal, m_controller->document().view(id).name(), &accepted);
    if (accepted)
        m_controller->renameView(id, name);
}

void MainWindow::deleteView(qds::core::ViewId id)
{
    const qds::core::Document &document = m_controller->document();
    if (document.views().size() <= 1)
        return;
    bool found = false;
    for (const qds::core::ViewDefinition *candidate : document.views())
        found = found || candidate->id() == id;
    if (!found)
        return;
    const qds::core::ViewDefinition &view = document.view(id);
    const auto answer = QMessageBox::question(this, tr("Delete View"),
        tr("Delete view '%1'? Its projections, layers, and view-private objects will be removed. You can undo this operation.")
            .arg(view.name()),
        QMessageBox::Yes | QMessageBox::No, QMessageBox::No);
    if (answer != QMessageBox::Yes)
        return;
    m_controller->deleteView(id);
}

void MainWindow::moveViewTab(int from, int to)
{
    if (from < 0 || to < 0 || from >= m_viewTabs->count() || to >= m_viewTabs->count()) {
        refreshViewTabs();
        return;
    }
    const qds::core::ViewId id = m_viewTabs->tabData(to).toULongLong();
    if (id == 0) {
        refreshViewTabs();
        return;
    }
    const int target = qMin(to, m_controller->document().views().size() - 1);
    m_controller->moveView(id, target);
}

void MainWindow::updateViewActions(qds::core::ViewId target)
{
    if (!m_newViewAction)
        return;
    if (target == 0)
        target = m_controller->activeViewId();
    const QVector<const qds::core::ViewDefinition *> views = m_controller->document().views();
    int index = -1;
    for (int current = 0; current < views.size(); ++current) {
        if (views[current]->id() == target)
            index = current;
    }
    for (QAction *action : {m_duplicateViewAction, m_renameViewAction, m_deleteViewAction})
        action->setData(static_cast<qulonglong>(target));
    m_duplicateViewAction->setEnabled(index >= 0);
    m_renameViewAction->setEnabled(index >= 0);
    m_deleteViewAction->setEnabled(index >= 0 && views.size() > 1);
}

void MainWindow::toggleCanvasMaximized()
{
    if (!m_canvasMaximized) {
        m_canvasWidgetVisibility.clear();
        for (QDockWidget *dock : findChildren<QDockWidget *>()) {
            m_canvasWidgetVisibility.push_back({dock, dock->isVisible()});
            dock->hide();
        }
        for (QToolBar *toolBar : findChildren<QToolBar *>()) {
            m_canvasWidgetVisibility.push_back({toolBar, toolBar->isVisible()});
            toolBar->hide();
        }
        m_canvasMaximized = true;
        return;
    }
    for (const auto &entry : m_canvasWidgetVisibility) {
        if (entry.first)
            entry.first->setVisible(entry.second);
    }
    m_canvasWidgetVisibility.clear();
    m_canvasMaximized = false;
}

void MainWindow::duplicateViewWorkspace(qds::core::ViewId source, qds::core::ViewId copy)
{
    qds::io::ViewWorkspace workspace = source == m_sceneViewId
        ? captureViewWorkspace(source) : m_viewWorkspaces.value(source);
    workspace.viewId = copy;
    m_viewWorkspaces.insert(copy, workspace);
}

void MainWindow::cycleView(int delta)
{
    const QVector<const qds::core::ViewDefinition *> views = m_controller->document().views();
    if (views.isEmpty())
        return;
    int current = 0;
    for (int index = 0; index < views.size(); ++index) {
        if (views[index]->id() == m_controller->activeViewId())
            current = index;
    }
    const int target = (current + delta % views.size() + views.size()) % views.size();
    m_controller->setActiveViewId(views[target]->id());
}

void MainWindow::activateElement(qds::core::EntityId id)
{
    const qds::core::Document &document = m_controller->document();
    qds::core::ViewId target = 0;
    if (document.view(m_controller->activeViewId()).isProjected(id)) {
        target = m_controller->activeViewId();
    } else {
        for (const qds::core::ViewDefinition *view : document.views()) {
            if (view->isProjected(id)) {
                target = view->id();
                break;
            }
        }
    }
    if (target == 0)
        return;
    m_controller->setActiveViewId(target);
    if (DiagramItem *item = m_scene->item(id)) {
        m_scene->clearSelection();
        item->setSelected(true);
        m_view->centerOn(item);
    }
}

qds::io::ViewWorkspace MainWindow::captureViewWorkspace(qds::core::ViewId id) const
{
    qds::io::ViewWorkspace workspace;
    workspace.viewId = id;
    workspace.hasViewport = true;
    workspace.zoom = m_view->transform().m11();
    const QPointF center = m_view->mapToScene(m_view->viewport()->rect().center());
    workspace.center = {center.x(), center.y()};
    workspace.hasScrollValues = true;
    workspace.scrollX = m_view->horizontalScrollBar()->value();
    workspace.scrollY = m_view->verticalScrollBar()->value();
    return workspace;
}

void MainWindow::restoreViewWorkspace(qds::core::ViewId id)
{
    const qds::io::ViewWorkspace workspace = m_viewWorkspaces.value(id);
    if (workspace.hasViewport) {
        m_view->setTransform(QTransform::fromScale(workspace.zoom, workspace.zoom));
        if (workspace.hasScrollValues) {
            m_view->horizontalScrollBar()->setValue(workspace.scrollX);
            m_view->verticalScrollBar()->setValue(workspace.scrollY);
        }
        m_view->centerOn(QPointF(workspace.center.x, workspace.center.y));
    } else if (!m_scene->items().isEmpty()) {
        m_view->centerOn(m_scene->itemsBoundingRect().center());
    }
}

bool MainWindow::openFile(const QString &fileName)
{
    if (m_editingLocked)
        return false;
    QString error;
    const QString suffix = QFileInfo(fileName).suffix().toLower();
    const bool nativeFormat = suffix == QStringLiteral("qds");
    const bool opened = nativeFormat ? m_controller->load(fileName, &error)
        : m_controller->importDocument(fileName, &error);
    if (!opened) {
        QMessageBox::warning(this, tr("Open failed"), error);
        return false;
    }

    setCurrentFile(nativeFormat ? fileName : QString(), QFileInfo(fileName).completeBaseName());
    m_recentFiles.add(fileName);
    updateRecentFiles();
    QFile::remove(recoveryFileName());
    applyWorkspace(m_controller->workspace());
    updateStatusIndicators();
    return true;
}

void MainWindow::closeEvent(QCloseEvent *event)
{
    if (maybeSave()) {
        if (m_canvasMaximized)
            toggleCanvasMaximized();
        saveWindowLayout();
        m_simulation->reset();
        QFile::remove(recoveryFileName());
        event->accept();
    } else {
        event->ignore();
    }
}

void MainWindow::dragEnterEvent(QDragEnterEvent *event)
{
    if (!m_editingLocked && isDocumentFileDrop(event->mimeData()))
        event->acceptProposedAction();
}

void MainWindow::dropEvent(QDropEvent *event)
{
    if (m_editingLocked || !isDocumentFileDrop(event->mimeData()))
        return;
    if (maybeSave())
        openFile(event->mimeData()->urls().front().toLocalFile());
    event->acceptProposedAction();
}

QAction *MainWindow::addToolAction(QActionGroup *toolGroup, QMenu *editMenu, QToolBar *editToolBar,
    const QString &text, DiagramScene::Tool tool, const char *iconName)
{
    QAction *action = new QAction(actionIcon(iconName), text, this);
    action->setCheckable(true);
    toolGroup->addAction(action);
    if (editMenu)
        editMenu->addAction(action);
    editToolBar->addAction(action);
    if (tool != DiagramScene::Tool::Select)
        m_creationToolActions.push_back(action);
    connect(action, &QAction::triggered, this, [this, tool]() {
        setTool(tool);
    });
    return action;
}

void MainWindow::addAlignAction(QMenu *editMenu, const QString &text, Qt::Alignment alignment, const char *iconName)
{
    QAction *action = new QAction(actionIcon(iconName), text, this);
    connect(action, &QAction::triggered, this, [this, alignment]() {
        m_scene->alignSelected(alignment);
    });
    editMenu->addAction(action);
    m_editingActions.push_back(action);
}

void MainWindow::addViewAction(QMenu *viewMenu, const QString &text, const QKeySequence &shortcut,
    void (DiagramView::*method)(), const char *iconName)
{
    QAction *action = new QAction(actionIcon(iconName), text, this);
    action->setShortcut(shortcut);
    connect(action, &QAction::triggered, m_view, method);
    viewMenu->addAction(action);
}

void MainWindow::addRouteMode(QMenu *routeMenu, const QString &text, qds::core::RouteMode mode, const char *iconName)
{
    QAction *action = new QAction(actionIcon(iconName), text, this);
    connect(action, &QAction::triggered, this, [this, mode]() {
        m_scene->setSelectedRouteMode(mode);
    });
    routeMenu->addAction(action);
    m_editingActions.push_back(action);
}

void MainWindow::createActions()
{
    QMenu *fileMenu = menuBar()->addMenu(tr("&File"));
    QToolBar *fileToolBar = addToolBar(tr("File"));
    fileToolBar->setObjectName(QStringLiteral("fileToolBar"));

    QAction *newAction = new QAction(actionIcon("new"), tr("&New"), this);
    newAction->setObjectName(QStringLiteral("newAction"));
    newAction->setShortcut(QKeySequence::New);
    connect(newAction, &QAction::triggered, this, &MainWindow::newFile);
    fileMenu->addAction(newAction);
    fileToolBar->addAction(newAction);
    m_editingActions.push_back(newAction);

    QAction *openAction = new QAction(actionIcon("open"), tr("&Open..."), this);
    openAction->setShortcut(QKeySequence::Open);
    connect(openAction, &QAction::triggered, this, &MainWindow::open);
    fileMenu->addAction(openAction);
    fileToolBar->addAction(openAction);
    m_editingActions.push_back(openAction);
    m_recentMenu = fileMenu->addMenu(actionIcon("open"), tr("Recent files"));

    QAction *saveAction = new QAction(actionIcon("save"), tr("&Save"), this);
    saveAction->setShortcut(QKeySequence::Save);
    connect(saveAction, &QAction::triggered, this, [this]() {
        save();
    });
    fileMenu->addAction(saveAction);
    fileToolBar->addAction(saveAction);

    QAction *saveAsAction = new QAction(actionIcon("save-as"), tr("Save &As..."), this);
    saveAsAction->setObjectName(QStringLiteral("saveAsAction"));
    saveAsAction->setShortcut(QKeySequence::SaveAs);
    connect(saveAsAction, &QAction::triggered, this, [this]() {
        saveAs();
    });
    fileMenu->addAction(saveAsAction);

    QAction *exportAction = new QAction(tr("Export XMILE..."), this);
    connect(exportAction, &QAction::triggered, this, &MainWindow::exportXmile);
    fileMenu->addAction(exportAction);
    QAction *exportPngAction = new QAction(tr("Export PNG..."), this);
    exportPngAction->setObjectName(QStringLiteral("exportPngAction"));
    connect(exportPngAction, &QAction::triggered, this, [this]() {
        exportPng();
    });
    fileMenu->addAction(exportPngAction);

    fileMenu->addSeparator();
    QAction *exitAction = new QAction(actionIcon("exit"), tr("E&xit"), this);
    exitAction->setShortcut(QKeySequence::Quit);
    connect(exitAction, &QAction::triggered, this, &QWidget::close);
    fileMenu->addAction(exitAction);

    QMenu *editMenu = menuBar()->addMenu(tr("&Edit"));
    QToolBar *editToolBar = addToolBar(tr("Edit"));
    editToolBar->setObjectName(QStringLiteral("editToolBar"));
    QAction *undoAction = new QAction(tr("&Undo"), this);
    undoAction->setObjectName(QStringLiteral("undoAction"));
    undoAction->setIcon(actionIcon("undo"));
    undoAction->setShortcut(QKeySequence::Undo);
    connect(undoAction, &QAction::triggered, this, [this]() {
        m_controller->undoStack().undo();
    });
    QAction *redoAction = new QAction(tr("&Redo"), this);
    redoAction->setObjectName(QStringLiteral("redoAction"));
    redoAction->setIcon(actionIcon("redo"));
    redoAction->setShortcut(QKeySequence::Redo);
    connect(redoAction, &QAction::triggered, this, [this]() {
        m_controller->undoStack().redo();
    });
    editMenu->addAction(undoAction);
    editMenu->addAction(redoAction);
    editMenu->addSeparator();
    editToolBar->addAction(undoAction);
    editToolBar->addAction(redoAction);
    m_undoAction = undoAction;
    m_redoAction = redoAction;
    editToolBar->addSeparator();
    QActionGroup *toolGroup = new QActionGroup(this);
    m_lockAction = new QAction(actionIcon("route-lock"), tr("Lock model"), this);
    m_lockAction->setObjectName(QStringLiteral("lockAction"));
    m_lockAction->setCheckable(true);
    connect(m_lockAction, &QAction::toggled, this, &MainWindow::setEditingLocked);
    editMenu->addAction(m_lockAction);
    editToolBar->addAction(m_lockAction);

    m_selectAction = addToolAction(toolGroup, nullptr, editToolBar, tr("Select"), DiagramScene::Tool::Select, "select");
    m_selectAction->setObjectName(QStringLiteral("selectAction"));
    m_selectAction->setChecked(true);
    QAction *variableAction = addToolAction(toolGroup, nullptr, editToolBar, tr("Variable"), DiagramScene::Tool::AddVariable, "variable");
    variableAction->setShortcut(QKeySequence(Qt::Key_3));
    QAction *stockAction = addToolAction(toolGroup, nullptr, editToolBar, tr("Stock"), DiagramScene::Tool::AddStock, "stock");
    stockAction->setShortcut(QKeySequence(Qt::Key_1));
    QAction *flowAction = addToolAction(toolGroup, nullptr, editToolBar, tr("Flow"), DiagramScene::Tool::AddFlow, "flow");
    flowAction->setShortcut(QKeySequence(Qt::Key_2));
    auto *connectorToolButton = new QToolButton(editToolBar);
    connectorToolButton->setObjectName(QStringLiteral("connectorToolButton"));
    connectorToolButton->setPopupMode(QToolButton::MenuButtonPopup);
    auto *connectorMenu = new QMenu(connectorToolButton);
    const struct {
        QString text;
        qds::core::ConnectorPolarity polarity;
        const char *iconName;
        const char *objectName;
    } connectorDefinitions[] = {
        {tr("Connector"), qds::core::ConnectorPolarity::None, "connect", "connectorAction"},
        {tr("Connector+"), qds::core::ConnectorPolarity::Positive, "connect-positive", "positiveConnectorAction"},
        {tr("Connector-"), qds::core::ConnectorPolarity::Negative, "connect-negative", "negativeConnectorAction"}};
    for (const auto &definition : connectorDefinitions) {
        QAction *action = new QAction(actionIcon(definition.iconName), definition.text, this);
        action->setObjectName(QLatin1String(definition.objectName));
        action->setCheckable(true);
        toolGroup->addAction(action);
        connectorMenu->addAction(action);
        m_creationToolActions.push_back(action);
        connect(action, &QAction::triggered, this, [this, connectorToolButton, action, polarity = definition.polarity]() {
            connectorToolButton->setDefaultAction(action);
            m_scene->setCreationPolarity(polarity);
            setTool(DiagramScene::Tool::Connect);
        });
        if (definition.polarity == qds::core::ConnectorPolarity::None) {
            connectorToolButton->setDefaultAction(action);
            action->setShortcut(QKeySequence(Qt::Key_4));
        }
    }
    connectorToolButton->setMenu(connectorMenu);
    editToolBar->addWidget(connectorToolButton);
    QAction *annotationAction = addToolAction(toolGroup, nullptr, editToolBar, tr("Comment"), DiagramScene::Tool::AddComment, "annotation");
    annotationAction->setShortcut(QKeySequence(Qt::Key_8));
    auto *loopToolButton = new QToolButton(editToolBar);
    loopToolButton->setObjectName(QStringLiteral("loopToolButton"));
    loopToolButton->setPopupMode(QToolButton::MenuButtonPopup);
    auto *loopMenu = new QMenu(loopToolButton);
    const struct {
        QString text;
        qds::core::LoopKind kind;
        const char *iconName;
        const char *objectName;
    } loopDefinitions[] = {
        {tr("Loop Identifier"), qds::core::LoopKind::Generic, "loop", "loopAction"},
        {tr("Reinforcing Loop"), qds::core::LoopKind::Reinforcing, "loop-reinforcing", "reinforcingLoopAction"},
        {tr("Balancing Loop"), qds::core::LoopKind::Balancing, "loop-balancing", "balancingLoopAction"}};
    for (const auto &definition : loopDefinitions) {
        QAction *action = new QAction(actionIcon(definition.iconName), definition.text, this);
        action->setObjectName(QLatin1String(definition.objectName));
        action->setCheckable(true);
        toolGroup->addAction(action);
        loopMenu->addAction(action);
        m_creationToolActions.push_back(action);
        connect(action, &QAction::triggered, this, [this, loopToolButton, action, kind = definition.kind]() {
            loopToolButton->setDefaultAction(action);
            m_scene->setLoopCreationKind(kind);
            setTool(DiagramScene::Tool::AddLoop);
        });
        if (definition.kind == qds::core::LoopKind::Generic)
            loopToolButton->setDefaultAction(action);
    }
    loopToolButton->setMenu(loopMenu);
    editToolBar->addWidget(loopToolButton);
    QAction *canvasChartAction = addToolAction(toolGroup, nullptr, editToolBar, tr("Canvas Chart"),
        DiagramScene::Tool::AddChart, "canvas-chart");
    canvasChartAction->setObjectName(QStringLiteral("canvasChartAction"));
    connect(canvasChartAction, &QAction::triggered, this, &MainWindow::createCanvasChart);
    QAction *sliderGroupAction = addToolAction(toolGroup, nullptr, editToolBar, tr("Parameter Panel"),
        DiagramScene::Tool::AddSliderGroup, "slider-group");
    sliderGroupAction->setObjectName(QStringLiteral("sliderGroupAction"));

    QAction *formulaAction = new QAction(tr("Formula editor..."), this);
    formulaAction->setObjectName(QStringLiteral("formulaEditorAction"));
    formulaAction->setEnabled(false);
    m_editingActions.push_back(formulaAction);
    QAction *displayAction = new QAction(tr("Display properties..."), this);
    displayAction->setObjectName(QStringLiteral("displayPropertiesAction"));
    displayAction->setEnabled(false);
    m_editingActions.push_back(displayAction);
    connect(formulaAction, &QAction::triggered, this, [this]() {
        if (const qds::core::ModelElement *element = m_scene->selectedModelElement())
            editFormula(element->id());
    });
    connect(displayAction, &QAction::triggered, this, [this]() {
        const QVector<qds::core::EntityId> selection = m_scene->selectedElementIds();
        if (selection.size() == 1 && !dynamic_cast<RoutedItem *>(m_scene->item(selection.front())))
            editDisplayProperties(selection.front());
    });

    connect(m_scene, &QGraphicsScene::selectionChanged, this, [this, formulaAction, displayAction]() {
        const qds::core::ModelElement *element = m_scene->selectedModelElement();
        formulaAction->setEnabled(element != nullptr && m_controller->canEditFromCanvas(element->id()));
        m_causesTreeAction->setEnabled(element != nullptr);
        m_usesTreeAction->setEnabled(element != nullptr);
        const QVector<qds::core::EntityId> selection = m_scene->selectedElementIds();
        displayAction->setEnabled(!m_editingLocked && selection.size() == 1
            && !dynamic_cast<RoutedItem *>(m_scene->item(selection.front()))
            && m_controller->canEditFromCanvas(selection.front()));
        m_sensitivityAction->setEnabled(!m_simulation->isBusy()
            && hasSensitivitySelection(*m_scene, m_controller->document()));
    });

    editToolBar->addSeparator();

    auto copySelection = [this]() {
        clipboard = m_controller->copyElements(m_scene->selectedElementIds());
    };
    auto pasteSelection = [this]() {
        const auto ids = m_controller->pasteClipboard(clipboard, QPointF(20.0, 20.0));
        m_scene->clearSelection();
        for (qds::core::EntityId id : ids) {
            if (DiagramItem *item = m_scene->item(id))
                item->setSelected(true);
        }
    };
    QAction *cutAction = new QAction(actionIcon("cut"), tr("Cut"), this);
    cutAction->setObjectName(QStringLiteral("cutAction"));
    cutAction->setShortcut(QKeySequence::Cut);
    connect(cutAction, &QAction::triggered, this, [this]() {
        const QVector<qds::core::EntityId> ids = m_scene->selectedElementIds();
        ClipboardData candidate = m_controller->copyElements(ids);
        if (candidate.empty())
            return;
        const auto answer = QMessageBox::warning(this, tr("Cut model elements"),
            tr("Cutting deletes the selected elements from the model. Continue?"),
            QMessageBox::Yes | QMessageBox::Cancel, QMessageBox::Cancel);
        if (answer != QMessageBox::Yes)
            return;
        clipboard = candidate;
        m_controller->removeElements(ids);
    });
    m_editingActions.push_back(cutAction);
    QAction *copyAction = new QAction(actionIcon("copy"), tr("Copy"), this);
    copyAction->setShortcut(QKeySequence::Copy);
    connect(copyAction, &QAction::triggered, this, copySelection);
    QAction *copyPngAction = new QAction(tr("Copy as PNG"), this);
    copyPngAction->setObjectName(QStringLiteral("copyPngAction"));
    connect(copyPngAction, &QAction::triggered, this, &MainWindow::copyPng);
    QAction *pasteAction = new QAction(actionIcon("paste"), tr("Paste"), this);
    pasteAction->setObjectName(QStringLiteral("pasteAction"));
    pasteAction->setShortcut(QKeySequence::Paste);
    connect(pasteAction, &QAction::triggered, this, pasteSelection);
    m_editingActions.push_back(pasteAction);
    QAction *duplicateAction = new QAction(actionIcon("duplicate"), tr("Duplicate"), this);
    duplicateAction->setShortcut(QKeySequence(Qt::CTRL | Qt::Key_D));
    connect(duplicateAction, &QAction::triggered, this, [this, copySelection, pasteSelection]() {
        copySelection();
        pasteSelection();
    });
    m_editingActions.push_back(duplicateAction);
    QAction *deleteAction = new QAction(actionIcon("remove-from-view"), tr("Remove from View"), this);
    deleteAction->setObjectName(QStringLiteral("removeFromViewAction"));
    deleteAction->setShortcut(QKeySequence(Qt::Key_Delete));
    connect(deleteAction, &QAction::triggered, m_scene, &DiagramScene::removeSelected);
    editToolBar->addAction(deleteAction);
    m_editingActions.push_back(deleteAction);
    QAction *deleteModelAction = new QAction(actionIcon("delete"), tr("Delete from Model..."), this);
    deleteModelAction->setObjectName(QStringLiteral("deleteFromModelAction"));
    connect(deleteModelAction, &QAction::triggered, m_scene, &DiagramScene::deleteSelectedFromModel);
    m_editingActions.push_back(deleteModelAction);
    auto *addToViewMenu = new QMenu(tr("Add to View"), this);
    addToViewMenu->setObjectName(QStringLiteral("addToViewMenu"));
    connect(addToViewMenu, &QMenu::aboutToShow, this, [this, addToViewMenu]() {
        addToViewMenu->clear();
        if (m_editingLocked || m_scene->selectedElementIds().isEmpty())
            return;
        for (const qds::core::ViewDefinition *view : m_controller->document().views()) {
            if (view->id() == m_controller->activeViewId())
                continue;
            QAction *action = addToViewMenu->addAction(view->name());
            action->setData(static_cast<qulonglong>(view->id()));
            connect(action, &QAction::triggered, this, [this, target = view->id()]() {
                m_scene->addSelectedToView(target);
            });
        }
    });
    m_editingActions.push_back(addToViewMenu->menuAction());
    QAction *selectAllAction = new QAction(actionIcon("select-all"), tr("Select all"), this);
    selectAllAction->setShortcut(QKeySequence::SelectAll);
    connect(selectAllAction, &QAction::triggered, m_scene, &DiagramScene::selectAllItems);

    editMenu->addSeparator();
    for (QAction *action : {selectAllAction, cutAction, copyAction, copyPngAction, addToViewMenu->menuAction(),
             pasteAction, duplicateAction, deleteAction, deleteModelAction})
        editMenu->addAction(action);
    editMenu->addSeparator();
    QMenu *layoutMenu = editMenu->addMenu(tr("Layout"));
    layoutMenu->setObjectName(QStringLiteral("layoutMenu"));
    addAlignAction(layoutMenu, tr("Align left"), Qt::AlignLeft, "align-left");
    addAlignAction(layoutMenu, tr("Align horizontal centers"), Qt::AlignHCenter, "align-hcenter");
    addAlignAction(layoutMenu, tr("Align right"), Qt::AlignRight, "align-right");
    addAlignAction(layoutMenu, tr("Align top"), Qt::AlignTop, "align-top");
    addAlignAction(layoutMenu, tr("Align vertical centers"), Qt::AlignVCenter, "align-vcenter");
    addAlignAction(layoutMenu, tr("Align bottom"), Qt::AlignBottom, "align-bottom");

    QAction *distributeHorizontal = new QAction(actionIcon("distribute-horizontal"), tr("Distribute horizontally"), this);
    connect(distributeHorizontal, &QAction::triggered, this, [this]() {
        m_scene->distributeSelected(true);
    });
    layoutMenu->addAction(distributeHorizontal);
    m_editingActions.push_back(distributeHorizontal);
    QAction *distributeVertical = new QAction(actionIcon("distribute-vertical"), tr("Distribute vertically"), this);
    connect(distributeVertical, &QAction::triggered, this, [this]() {
        m_scene->distributeSelected(false);
    });
    layoutMenu->addAction(distributeVertical);
    m_editingActions.push_back(distributeVertical);

    QMenu *simulationMenu = menuBar()->addMenu(tr("&Simulation"));
    QToolBar *simulationToolBar = addToolBar(tr("Simulation"));
    simulationToolBar->setObjectName(QStringLiteral("simulationToolBar"));
    QLabel *runNameLabel = new QLabel(tr("Run name:"), simulationToolBar);
    simulationToolBar->addWidget(runNameLabel);
    m_runName = new QComboBox(simulationToolBar);
    m_runName->setObjectName(QStringLiteral("runNameCombo"));
    m_runName->setEditable(true);
    m_runName->setInsertPolicy(QComboBox::NoInsert);
    m_runName->addItem(QStringLiteral("Run1"));
    m_runName->setMaximumWidth(180);
    simulationToolBar->addWidget(m_runName);
    m_runAction = new QAction(actionIcon("run"), tr("Run"), this);
    m_runAction->setObjectName(QStringLiteral("runAction"));
    m_runAction->setShortcut(QKeySequence(Qt::CTRL | Qt::Key_R));
    m_cancelAction = new QAction(actionIcon("cancel"), tr("Cancel"), this);
    m_cancelAction->setObjectName(QStringLiteral("cancelAction"));
    m_liveSimulationAction = new QAction(actionIcon("live-simulation"), tr("Live simulation"), this);
    m_liveSimulationAction->setObjectName(QStringLiteral("liveSimulationAction"));
    m_liveSimulationAction->setCheckable(true);
    m_interactiveSimulationAction = new QAction(actionIcon("interactive-simulation"), tr("Interactive simulation"), this);
    m_interactiveSimulationAction->setObjectName(QStringLiteral("interactiveSimulationAction"));
    m_interactiveSimulationAction->setCheckable(true);
    m_assertionCheckingAction = new QAction(actionIcon("assertion-checking"), tr("Assertion Checking"), this);
    m_assertionCheckingAction->setObjectName(QStringLiteral("assertionCheckingAction"));
    m_assertionCheckingAction->setCheckable(true);
    m_assertionCheckingAction->setToolTip(tr("When enabled, stop simulation on assertion violations"));
    m_snapshotAction = new QAction(actionIcon("snapshot"), tr("Take snapshot"), this);
    m_snapshotAction->setObjectName(QStringLiteral("snapshotAction"));
    m_snapshotAction->setEnabled(false);
    QAction *graphAction = new QAction(actionIcon("graph"), tr("Graph"), this);
    graphAction->setObjectName(QStringLiteral("graphAction"));
    QAction *causesStripAction = new QAction(actionIcon("causes-strip"), tr("Causes Strip"), this);
    causesStripAction->setObjectName(QStringLiteral("causesStripAction"));
    QAction *runsCompareAction = new QAction(actionIcon("runs-compare"), tr("Compare Parameters"), this);
    runsCompareAction->setObjectName(QStringLiteral("runsCompareAction"));
    QAction *tableAction = new QAction(actionIcon("table"), tr("Table"), this);
    tableAction->setObjectName(QStringLiteral("tableAction"));
    connect(runsCompareAction, &QAction::triggered, this, [this]() {
        showSimulationResults(SimulationResultView::RunsCompare);
    });
    connect(graphAction, &QAction::triggered, this, [this]() {
        showSimulationResults(SimulationResultView::Graph);
    });
    connect(causesStripAction, &QAction::triggered, this, [this]() {
        showSimulationResults(SimulationResultView::CausesStrip);
    });
    connect(tableAction, &QAction::triggered, this, [this]() {
        showSimulationResults(SimulationResultView::Table);
    });
    m_sensitivityAction = new QAction(actionIcon("sensitivity"), tr("Sensitivity to all..."), this);
    m_sensitivityAction->setObjectName(QStringLiteral("sensitivityAction"));
    m_sensitivityAction->setEnabled(false);
    m_monteCarloAction = new QAction(actionIcon("monte-carlo"), tr("Monte Carlo..."), this);
    m_monteCarloAction->setObjectName(QStringLiteral("monteCarloAction"));
    m_simulationSettingsAction = new QAction(actionIcon("simulation-settings"), tr("Simulation settings"), this);
    m_simulationSettingsAction->setObjectName(QStringLiteral("simulationSettingsAction"));
    m_manageRunsAction = new QAction(actionIcon("open"), tr("Manage Runs..."), this);
    m_manageRunsAction->setObjectName(QStringLiteral("manageRunsAction"));
    connect(m_manageRunsAction, &QAction::triggered, this, [this]() {
        RunManagerDialog dialog(m_simulation, this);
        dialog.exec();
    });
    for (QAction *action : {m_runAction, m_cancelAction, m_liveSimulationAction, m_snapshotAction,
             m_interactiveSimulationAction, m_assertionCheckingAction, m_sensitivityAction, m_monteCarloAction, graphAction, tableAction, causesStripAction, runsCompareAction,
             m_manageRunsAction, m_simulationSettingsAction, m_lockAction})
        simulationMenu->addAction(action);
    for (QAction *action : {m_runAction, m_liveSimulationAction, m_cancelAction, m_snapshotAction,
             m_interactiveSimulationAction, m_assertionCheckingAction, m_sensitivityAction, m_monteCarloAction, graphAction, tableAction, causesStripAction, runsCompareAction,
             m_simulationSettingsAction})
        simulationToolBar->addAction(action);
    addToolBarBreak(Qt::TopToolBarArea);
    m_interactiveToolBar = addToolBar(tr("Interactive Simulation"));
    m_interactiveToolBar->setObjectName(QStringLiteral("interactiveSimulationToolBar"));
    m_interactiveBackwardAction = new QAction(actionIcon("undo"), tr("Backward"), this);
    m_interactiveBackwardAction->setObjectName(QStringLiteral("interactiveBackwardAction"));
    m_interactiveForwardAction = new QAction(actionIcon("redo"), tr("Forward"), this);
    m_interactiveForwardAction->setObjectName(QStringLiteral("interactiveForwardAction"));
    m_interactiveForwardEndAction = new QAction(actionIcon("forward-end"), tr("Forward to End"), this);
    m_interactiveForwardEndAction->setObjectName(QStringLiteral("interactiveForwardEndAction"));
    m_interactiveSteps = new QSpinBox(m_interactiveToolBar);
    m_interactiveSteps->setObjectName(QStringLiteral("interactiveStepCount"));
    m_interactiveSteps->setRange(1, 1000000);
    m_interactiveSteps->setValue(1);
    m_interactiveStepLabel = new QLabel(m_interactiveToolBar);
    m_interactiveStepLabel->setObjectName(QStringLiteral("interactiveCurrentStep"));
    m_interactiveToolBar->addAction(m_interactiveBackwardAction);
    m_interactiveToolBar->addAction(m_interactiveForwardAction);
    m_interactiveToolBar->addWidget(m_interactiveSteps);
    m_interactiveToolBar->addAction(m_interactiveForwardEndAction);
    m_interactiveToolBar->addWidget(m_interactiveStepLabel);
    m_interactiveToolBar->addAction(m_snapshotAction);
    m_interactiveToolBar->hide();
    connect(m_interactiveBackwardAction, &QAction::triggered, this, [this]() {
        m_simulation->rewindInteractive(m_interactiveSteps->value());
    });
    connect(m_interactiveForwardAction, &QAction::triggered, this, [this]() {
        m_simulation->advanceInteractive(m_interactiveSteps->value());
    });
    connect(m_interactiveForwardEndAction, &QAction::triggered, this, [this]() {
        m_simulation->advanceInteractive(m_simulation->interactiveTotalSteps() - m_simulation->interactiveCurrentStep());
    });
    connect(m_runAction, &QAction::triggered, this, &MainWindow::runSimulation);
    connect(m_runName->lineEdit(), &QLineEdit::returnPressed, this, &MainWindow::runSimulation);
    connect(m_cancelAction, &QAction::triggered, this, [this]() {
        if (m_simulation->liveSimulationEnabled())
            m_simulation->setLiveSimulationEnabled(false);
        if (m_simulation->interactiveSimulationEnabled())
            m_simulation->setInteractiveSimulationEnabled(false);
        m_simulation->cancel();
    });
    connect(m_liveSimulationAction, &QAction::toggled, this, [this](bool enabled) {
        m_simulation->setLiveSimulationEnabled(enabled);
        m_liveSimulationAction->setChecked(m_simulation->liveSimulationEnabled());
    });
    connect(m_interactiveSimulationAction, &QAction::toggled, this, [this](bool enabled) {
        if (enabled) {
            m_editingLockedBeforeInteractive = m_editingLocked;
        } else if (m_simulation->interactiveSimulationEnabled()
            && m_simulation->interactiveCurrentStep() == m_simulation->interactiveTotalSteps()
            && !m_simulation->interactiveBranchSnapshotted()) {
            const QMessageBox::StandardButton choice = QMessageBox::question(this, tr("Interactive simulation"),
                tr("Create a snapshot of the current branch before stopping?"),
                QMessageBox::Yes | QMessageBox::No | QMessageBox::Cancel, QMessageBox::Yes);
            if (choice == QMessageBox::Cancel) {
                m_interactiveSimulationAction->setChecked(true);
                return;
            }
            if (choice == QMessageBox::Yes && m_simulation->takeSnapshot() == 0) {
                m_interactiveSimulationAction->setChecked(true);
                return;
            }
        }
        if (!m_simulation->setInteractiveSimulationEnabled(enabled))
            m_interactiveSimulationAction->setChecked(m_simulation->interactiveSimulationEnabled());
    });
    connect(m_assertionCheckingAction, &QAction::toggled, this, [this](bool enabled) {
        if (!m_simulation->setAssertionCheckingEnabled(enabled))
            m_assertionCheckingAction->setChecked(m_simulation->assertionCheckingEnabled());
    });
    connect(m_simulation, &SimulationController::assertionCheckingChanged, this, [this](bool enabled) {
        m_assertionCheckingAction->setChecked(enabled);
        updateSimulationControls();
    });
    connect(m_simulation, &SimulationController::interactiveSimulationChanged, this, [this](bool enabled) {
        if (enabled) {
            setEditingLocked(true);
        } else if (!m_simulation->liveSimulationEnabled() && !m_simulation->isBusy()) {
            setEditingLocked(m_editingLockedBeforeInteractive);
        }
        m_interactiveSimulationAction->setChecked(enabled);
        if (enabled)
            ensureInteractiveToolBarRow();
        m_interactiveToolBar->setVisible(enabled);
        m_interactiveToolBar->toggleViewAction()->setEnabled(enabled);
        updateSimulationControls();
    });
    connect(m_simulation, &SimulationController::interactiveRunReady, this,
        [this](const std::shared_ptr<const qds::core::SimulationRun> &run) {
            if (run && run->status() == qds::core::SimulationRunStatus::Completed && m_assertionIssuesVisible)
                updateIssueList({});
            refreshInteractiveCanvas();
            updateInteractiveControls();
        });
    connect(m_simulation, &SimulationController::liveSimulationChanged, this, [this](bool enabled) {
        if (enabled)
            setEditingLocked(true);
        m_liveSimulationAction->setChecked(enabled);
        updateSimulationControls();
    });
    connect(m_simulation, &SimulationController::liveRunReady, this,
        [this](const std::shared_ptr<const qds::core::SimulationRun> &run) {
            if (run && run->status() == qds::core::SimulationRunStatus::Completed && m_assertionIssuesVisible)
                updateIssueList({});
            refreshLiveCanvasCharts();
            updateSimulationControls();
            if (run && run->status() == qds::core::SimulationRunStatus::Completed)
                showAutomaticSimulationResults();
        });
    connect(m_snapshotAction, &QAction::triggered, this, [this]() {
        const qds::core::RunId id = m_simulation->takeSnapshot();
        if (id == 0)
            return;
        statusBar()->showMessage(tr("Saved %1").arg(m_simulation->runEntries().front().displayName), 5000);
    });
    connect(m_simulationSettingsAction, &QAction::triggered, this, &MainWindow::openSimulationSettings);
    connect(m_sensitivityAction, &QAction::triggered, this, &MainWindow::showSensitivity);
    connect(m_monteCarloAction, &QAction::triggered, this, &MainWindow::showMonteCarlo);
    updateSimulationControls();

    QMenu *viewMenu = menuBar()->addMenu(tr("&View"));
    m_panelsMenu = viewMenu->addMenu(tr("Panels"));
    m_panelsMenu->setObjectName(QStringLiteral("panelsMenu"));
    m_toolbarsMenu = viewMenu->addMenu(tr("Toolbars"));
    m_toolbarsMenu->setObjectName(QStringLiteral("toolbarsMenu"));
    viewMenu->addSeparator();
    for (QAction *action : {m_newViewAction, m_duplicateViewAction, m_renameViewAction, m_deleteViewAction})
        viewMenu->addAction(action);
    connect(viewMenu, &QMenu::aboutToShow, this, [this]() { updateViewActions(); });
    viewMenu->addSeparator();
    addViewAction(viewMenu, tr("Zoom in"), QKeySequence::ZoomIn, &DiagramView::zoomIn, "zoom-in");
    addViewAction(viewMenu, tr("Zoom out"), QKeySequence::ZoomOut, &DiagramView::zoomOut, "zoom-out");
    addViewAction(viewMenu, tr("Actual size"), QKeySequence(Qt::CTRL | Qt::Key_0), &DiagramView::resetZoom, "zoom-actual");
    addViewAction(viewMenu, tr("Fit all"), QKeySequence(Qt::Key_F), &DiagramView::fitAll, "fit-all");
    addViewAction(viewMenu, tr("Fit selection"), QKeySequence(Qt::SHIFT | Qt::Key_F), &DiagramView::fitSelection, "fit-selection");

    QAction *gridAction = new QAction(actionIcon("grid"), tr("Show grid"), this);
    gridAction->setCheckable(true);
    gridAction->setChecked(true);
    connect(gridAction, &QAction::toggled, m_scene, &DiagramScene::setGridVisible);
    viewMenu->addAction(gridAction);
    QAction *snapAction = new QAction(actionIcon("snap"), tr("Snap to grid"), this);
    snapAction->setCheckable(true);
    snapAction->setChecked(true);
    connect(snapAction, &QAction::toggled, m_scene, &DiagramScene::setSnapEnabled);
    viewMenu->addAction(snapAction);

    QMenu *routeMenu = editMenu->addMenu(tr("&Routing"));
    addRouteMode(routeMenu, tr("Straight"), qds::core::RouteMode::Straight, "route-straight");
    addRouteMode(routeMenu, tr("Orthogonal"), qds::core::RouteMode::Orthogonal, "route-orthogonal");
    addRouteMode(routeMenu, tr("Bezier"), qds::core::RouteMode::Bezier, "route-bezier");
    QAction *resetRoute = new QAction(actionIcon("route-reset"), tr("Reset automatic route"), this);
    connect(resetRoute, &QAction::triggered, m_scene, &DiagramScene::resetSelectedRoute);
    routeMenu->addAction(resetRoute);
    m_editingActions.push_back(resetRoute);
    QAction *toggleLock = new QAction(actionIcon("route-lock"), tr("Lock/unlock route"), this);
    connect(toggleLock, &QAction::triggered, m_scene, &DiagramScene::toggleSelectedRouteLock);
    routeMenu->addAction(toggleLock);
    m_editingActions.push_back(toggleLock);
    QAction *rerouteAll = new QAction(actionIcon("route-reroute"), tr("Reroute all"), this);
    connect(rerouteAll, &QAction::triggered, m_scene, &DiagramScene::rerouteAll);
    routeMenu->addAction(rerouteAll);
    m_editingActions.push_back(rerouteAll);

    QMenu *toolsMenu = menuBar()->addMenu(tr("&Tools"));
    QAction *settingsAction = new QAction(actionIcon("settings"), tr("Settings..."), this);
    settingsAction->setObjectName(QStringLiteral("appSettingsAction"));
    toolsMenu->addAction(settingsAction);
    connect(settingsAction, &QAction::triggered, this, &MainWindow::openAppSettings);

    QMenu *helpMenu = menuBar()->addMenu(tr("&Help"));
    helpMenu->setObjectName(QStringLiteral("helpMenu"));
    QAction *userGuideAction = new QAction(tr("User Guide"), this);
    userGuideAction->setObjectName(QStringLiteral("userGuideAction"));
    userGuideAction->setShortcut(QKeySequence(Qt::Key_F1));
    helpMenu->addAction(userGuideAction);
    connect(userGuideAction, &QAction::triggered, this,
        [this]() { showDocumentation(DocumentationKind::UserGuide); });
    QAction *modelingReferenceAction = new QAction(tr("Modeling Language Reference"), this);
    modelingReferenceAction->setObjectName(QStringLiteral("modelingReferenceAction"));
    helpMenu->addAction(modelingReferenceAction);
    connect(modelingReferenceAction, &QAction::triggered, this,
        [this]() { showDocumentation(DocumentationKind::ModelingReference); });
    helpMenu->addSeparator();
    QAction *aboutAction = new QAction(tr("About ZhiChangSim..."), this);
    aboutAction->setObjectName(QStringLiteral("aboutAction"));
    aboutAction->setMenuRole(QAction::AboutRole);
    helpMenu->addAction(aboutAction);
    connect(aboutAction, &QAction::triggered, this, &MainWindow::showAbout);

    QMenu *modelMenu = new QMenu(tr("&Model"), this);
    QAction *checkModel = new QAction(tr("Check Model"), this);
    checkModel->setObjectName(QStringLiteral("checkModelAction"));
    checkModel->setShortcut(QKeySequence(Qt::CTRL | Qt::Key_T));
    modelMenu->addAction(checkModel);
    connect(checkModel, &QAction::triggered, this, [this]() {
        presentIssues(qds::core::validateDocument(m_controller->document()),
            tr("Model check completed: no issues found."));
    });
    QAction *unitsCheck = new QAction(tr("Units Check"), this);
    unitsCheck->setObjectName(QStringLiteral("unitsCheckAction"));
    unitsCheck->setShortcut(QKeySequence(Qt::CTRL | Qt::Key_U));
    modelMenu->addAction(unitsCheck);
    connect(unitsCheck, &QAction::triggered, this, [this]() {
        presentIssues(qds::core::validateUnits(m_controller->document()),
            tr("Units check completed: no issues found."));
    });
    modelMenu->addSeparator();
    m_causesTreeAction = new QAction(tr("Causes Tree"), this);
    m_causesTreeAction->setObjectName(QStringLiteral("causesTreeAction"));
    m_causesTreeAction->setEnabled(false);
    modelMenu->addAction(m_causesTreeAction);
    connect(m_causesTreeAction, &QAction::triggered, this, &MainWindow::showCausesTree);
    m_usesTreeAction = new QAction(tr("Uses Tree"), this);
    m_usesTreeAction->setObjectName(QStringLiteral("usesTreeAction"));
    m_usesTreeAction->setEnabled(false);
    modelMenu->addAction(m_usesTreeAction);
    connect(m_usesTreeAction, &QAction::triggered, this, &MainWindow::showUsesTree);
    m_causalChainAction = new QAction(tr("Causal Chain"), this);
    m_causalChainAction->setObjectName(QStringLiteral("causalChainAction"));
    m_causalChainAction->setEnabled(false);
    modelMenu->addAction(m_causalChainAction);
    connect(m_causalChainAction, &QAction::triggered, this, &MainWindow::showCausalChain);
    m_loopAnalysisAction = new QAction(tr("Loop Analysis"), this);
    m_loopAnalysisAction->setObjectName(QStringLiteral("loopAnalysisAction"));
    m_loopAnalysisAction->setEnabled(false);
    modelMenu->addAction(m_loopAnalysisAction);
    connect(m_loopAnalysisAction, &QAction::triggered, this, &MainWindow::showLoopAnalysis);
    menuBar()->insertMenu(simulationMenu->menuAction(), viewMenu);
    menuBar()->insertMenu(simulationMenu->menuAction(), modelMenu);
}

void MainWindow::createDockWidgets()
{
    QDockWidget *modelDock = new QDockWidget(tr("Model"), this);
    modelDock->setObjectName(QStringLiteral("modelDock"));
    ModelPanel *modelPanel = new ModelPanel(m_controller, modelDock, m_lockAction);
    modelDock->setWidget(modelPanel);
    addDockWidget(Qt::RightDockWidgetArea, modelDock);
    connect(modelPanel, &ModelPanel::elementActivated, this, [this](qds::core::EntityId id) {
        activateElement(id);
    });
    connect(modelPanel, &ModelPanel::addToViewRequested, this, [this](qds::core::EntityId id) {
        if (m_editingLocked)
            return;
        if (!m_controller->addProjection(id, m_view->mapToScene(m_view->viewport()->rect().center())))
            statusBar()->showMessage(tr("The element already exists or the active Layer does not allow this operation."), 5000);
    });
    connect(modelPanel, &ModelPanel::elementSelected, this, [this](qds::core::EntityId id) {
        if (DiagramItem *item = m_scene->item(id)) {
            m_scene->clearSelection();
            item->setSelected(true);
        }
    });
    connect(modelPanel, &ModelPanel::formulaEditorRequested, this, &MainWindow::editFormula);
    connect(modelPanel, &ModelPanel::lookupActivated, this, &MainWindow::editLookup);
    connect(modelPanel, &ModelPanel::dataActivated, this, &MainWindow::editData);
    connect(modelPanel, &ModelPanel::macroActivated, this, &MainWindow::editMacro);
    connect(modelPanel, &ModelPanel::assertionActivated, this, &MainWindow::editAssertion);
    connect(modelPanel, &ModelPanel::newDefinitionRequested, this, &MainWindow::createDefinition);
    connect(modelPanel, &ModelPanel::showFlowRequested, this, [this](qds::core::EntityId id) {
        if (m_editingLocked)
            return;
        const QPointF center = m_view->mapToScene(m_view->viewport()->rect().center());
        if (m_controller->showFlowInCurrentView(id, center)) {
            m_scene->clearSelection();
            if (DiagramItem *item = m_scene->item(id)) {
                item->setSelected(true);
                m_view->fitSelection();
            }
        } else {
            statusBar()->showMessage(tr("The Flow endpoints or active Layer do not allow this operation."), 5000);
        }
    });

    QDockWidget *layerDock = new QDockWidget(tr("Layer"), this);
    layerDock->setObjectName(QStringLiteral("layerDock"));
    LayerPanel *layerPanel = new LayerPanel(m_controller, layerDock, m_lockAction);
    layerDock->setWidget(layerPanel);
    addDockWidget(Qt::RightDockWidgetArea, layerDock);
    splitDockWidget(modelDock, layerDock, Qt::Vertical);
    connect(m_lockAction, &QAction::toggled, layerPanel, &LayerPanel::refresh);
    connect(m_scene, &DiagramScene::operationRejected, this, [this](const QString &message) {
        statusBar()->showMessage(message, 5000);
    });

    QDockWidget *issuesDock = new QDockWidget(tr("Model validation"), this);
    issuesDock->setObjectName(QStringLiteral("issuesDock"));
    m_issueList = new QListWidget(issuesDock);
    m_issueList->setObjectName(QStringLiteral("issueList"));
    issuesDock->setWidget(m_issueList);
    addDockWidget(Qt::BottomDockWidgetArea, issuesDock);
    connect(m_issueList, &QListWidget::itemDoubleClicked, this, [this](QListWidgetItem *item) {
        const QString assertion = item->data(Qt::UserRole + 1).toString();
        if (!assertion.isEmpty()) {
            editAssertion(assertion);
            return;
        }
        const qds::core::EntityId id = item->data(Qt::UserRole).toULongLong();
        activateElement(id);
    });

    m_resultsDialog = new QDialog(this);
    m_resultsDialog->setObjectName(QStringLiteral("runResultsDialog"));
    m_resultsDialog->setWindowTitle(tr("Run results"));
    m_resultsDialog->setModal(false);
    m_resultsDialog->setAttribute(Qt::WA_DeleteOnClose, false);
    m_resultsDialog->setSizeGripEnabled(true);
    m_resultsDialog->resize(800, 480);
    m_results = new SimulationResultsWidget(m_simulation, m_controller, m_resultsDialog);
    auto *resultsLayout = new QVBoxLayout(m_resultsDialog);
    resultsLayout->setContentsMargins(0, 0, 0, 0);
    resultsLayout->addWidget(m_results);
    m_resultsDialog->hide();
    connect(m_simulation, &SimulationController::runTerminated, this,
        [this](const std::shared_ptr<const qds::core::SimulationRun> &run) {
            if (run->status() != qds::core::SimulationRunStatus::Completed)
                return;
            const auto &runs = m_simulation->runs();
            const auto completed = std::find_if(runs.begin(), runs.end(), [this](const SimulationRun &candidate) {
                return candidate.id() == m_simulation->lastRunId();
            });
            if (completed != runs.end() && !m_simulation->isOutdated(*completed))
                showAutomaticSimulationResults();
        });
    connect(m_simulation, &SimulationController::namedRunsChanged, this, [this]() {
        updateRunNameChoices();
        refreshCanvasCharts();
        if (m_simulation->runs().isEmpty())
            m_runName->setCurrentText(nextAvailableRunName());
    });
    for (QDockWidget *dock : findChildren<QDockWidget *>())
        m_panelsMenu->addAction(dock->toggleViewAction());
    for (QToolBar *toolBar : findChildren<QToolBar *>())
        m_toolbarsMenu->addAction(toolBar->toggleViewAction());
    refreshValidation();
}

bool MainWindow::editFormula(qds::core::EntityId id)
{
    if (!dynamic_cast<const qds::core::ModelElement *>(m_controller->document().find(id)))
        return false;
    ModelElementEditorDialog dialog(m_controller, id, this);
    dialog.setReadOnly(m_editingLocked);
    return dialog.exec() == QDialog::Accepted;
}

void MainWindow::createDefinition(qds::core::ElementKind kind)
{
    if (m_editingLocked)
        return;
    if (kind == qds::core::ElementKind::Lookup) {
        editLookup(0);
        return;
    }
    if (kind == qds::core::ElementKind::Data) {
        editData(0);
        return;
    }
    if (kind != qds::core::ElementKind::Stock && kind != qds::core::ElementKind::Variable)
        return;
    if (!m_controller->canCreateInActiveLayer()) {
        statusBar()->showMessage(tr("The active Layer must be visible and unlocked."), 5000);
        return;
    }
    m_controller->undoStack().beginMacro(tr("Create definition"));
    const qds::core::EntityId id = m_controller->createVariable(kind, QPointF());
    if (id == 0) {
        m_controller->undoStack().endMacro();
        return;
    }
    ModelElementEditorDialog dialog(m_controller, id, this);
    const int result = dialog.exec();
    m_controller->undoStack().endMacro();
    if (result != QDialog::Accepted)
        m_controller->undoStack().undo();
}

void MainWindow::editLookup(qds::core::EntityId id)
{
    if (m_editingLocked)
        return;
    const bool create = id == 0;
    if (create)
        m_controller->undoStack().beginMacro(tr("Create lookup"));
    const qds::core::EntityId target = create ? m_controller->createLookup(QPointF()) : id;
    if (target == 0) {
        if (create)
            m_controller->undoStack().endMacro();
        return;
    }
    ModelElementEditorDialog dialog(m_controller, target, this);
    const int result = dialog.exec();
    if (create) {
        m_controller->undoStack().endMacro();
        if (result != QDialog::Accepted)
            m_controller->undoStack().undo();
    }
}

void MainWindow::editData(qds::core::EntityId id)
{
    if (m_editingLocked)
        return;
    const bool create = id == 0;
    if (create)
        m_controller->undoStack().beginMacro(tr("Create data"));
    const qds::core::EntityId target = create ? m_controller->createVariable(qds::core::ElementKind::Data, QPointF()) : id;
    if (target == 0) {
        if (create)
            m_controller->undoStack().endMacro();
        return;
    }
    ModelElementEditorDialog dialog(m_controller, target, this);
    const int result = dialog.exec();
    if (create) {
        m_controller->undoStack().endMacro();
        if (result != QDialog::Accepted)
            m_controller->undoStack().undo();
    }
}

void MainWindow::editMacro(const qds::core::MacroSignature &signature)
{
    if (m_editingLocked)
        return;
    MacroEditorDialog dialog(m_controller, signature, this);
    dialog.exec();
}

void MainWindow::editAssertion(const QString &nameKey)
{
    AssertionEditorDialog dialog(m_controller, nameKey, this);
    dialog.setReadOnly(m_editingLocked);
    dialog.exec();
}

void MainWindow::editDisplayProperties(qds::core::EntityId id)
{
    if (m_editingLocked)
        return;
    if (!m_controller->document().find(id) || dynamic_cast<RoutedItem *>(m_scene->item(id)))
        return;
    DisplayPropertiesDialog dialog(m_controller, id, this);
    dialog.exec();
}

void MainWindow::restoreWindowLayout()
{
    QSettings settings;
    restoreGeometry(settings.value(QStringLiteral("mainWindow/geometry")).toByteArray());
    restoreState(settings.value(QStringLiteral("mainWindow/state")).toByteArray());
    ensureInteractiveToolBarRow();
    if (m_interactiveToolBar && (!m_simulation || !m_simulation->interactiveSimulationEnabled()))
        m_interactiveToolBar->hide();
}

void MainWindow::saveWindowLayout()
{
    QSettings settings;
    settings.setValue(QStringLiteral("mainWindow/geometry"), saveGeometry());
    settings.setValue(QStringLiteral("mainWindow/state"), saveState());
}

void MainWindow::updateStatusIndicators()
{
    m_zoomIndicator->setText(tr("Zoom: %1%").arg(qRound(m_view->zoomFactor() * 100.0)));
}

qds::io::Workspace MainWindow::currentWorkspace()
{
    qds::io::Workspace workspace;
    workspace.activeViewId = m_controller->activeViewId();
    workspace.customRunDirectory = m_simulation->usesCustomResultsDirectory();
    workspace.runDirectory = m_simulation->configuredResultsDirectory();
    m_viewWorkspaces.insert(m_sceneViewId, captureViewWorkspace(m_sceneViewId));
    for (const qds::core::ViewDefinition *view : m_controller->document().views())
        workspace.views.push_back(m_viewWorkspaces.value(view->id(), qds::io::ViewWorkspace {view->id()}));
    return workspace;
}

void MainWindow::applyWorkspace(const qds::io::Workspace &workspace)
{
    m_viewWorkspaces.clear();
    for (const qds::io::ViewWorkspace &view : workspace.views)
        m_viewWorkspaces.insert(view.viewId, view);
    m_controller->setActiveViewId(workspace.activeViewId);
    m_sceneViewId = m_controller->activeViewId();
    restoreViewWorkspace(m_sceneViewId);
    m_simulation->configureDocument(m_controller->nativePath(), workspace.customRunDirectory, workspace.runDirectory);
    refreshViewTabs();
}

void MainWindow::createCanvasChart()
{
    if (m_editingLocked)
        return;
    setTool(DiagramScene::Tool::AddChart);
}

void MainWindow::reconcileChartSessions()
{
    if (!m_controller || !m_simulation || !m_scene)
        return;
    QSet<qds::core::EntityId> chartIds;
    for (const qds::core::ViewDefinition *view : m_controller->document().views()) {
        for (const qds::core::DocumentElement *element : view->projectedElements()) {
            if (element->kind() == qds::core::ElementKind::Chart)
                chartIds.insert(element->id());
        }
    }
    for (auto it = m_chartSessions.begin(); it != m_chartSessions.end();) {
        if (!chartIds.contains(it.key()))
            it = m_chartSessions.erase(it);
        else
            ++it;
    }
    QSet<qds::core::RunId> catalogIds;
    for (const RunCatalogEntry &entry : m_simulation->runEntries())
        catalogIds.insert(entry.id);
    const QVector<qds::core::SimulationRun> loadedRuns = m_simulation->runs();
    for (qds::core::EntityId chartId : chartIds) {
        ChartRunSession &session = m_chartSessions[chartId];
        for (auto it = session.visibleRunIds.begin(); it != session.visibleRunIds.end();) {
            if (!catalogIds.contains(*it))
                it = session.visibleRunIds.erase(it);
            else
                ++it;
        }
        for (auto it = session.initializedRunIds.begin(); it != session.initializedRunIds.end();) {
            if (!catalogIds.contains(*it))
                it = session.initializedRunIds.erase(it);
            else
                ++it;
        }
        for (const qds::core::SimulationRun &run : loadedRuns) {
            if (session.initializedRunIds.contains(run.id()))
                continue;
            session.initializedRunIds.insert(run.id());
            session.visibleRunIds.insert(run.id());
        }
    }
}

void MainWindow::refreshCanvasChartWidgets(qds::core::EntityId target)
{
    if (!m_controller || !m_simulation || !m_scene)
        return;
    for (QGraphicsItem *graphicsItem : m_scene->items()) {
        auto *chartItem = qobject_cast<ChartItem *>(graphicsItem->toGraphicsObject());
        if (!chartItem)
            continue;
        CanvasChartWidget *widget = chartItem->widget();
        const qds::core::EntityId chartId = chartItem->id();
        if (target != 0 && chartId != target)
            continue;
        if (!widget->property("chartSessionInitialized").toBool()) {
            widget->setProperty("chartSessionInitialized", true);
            widget->setControllers(m_simulation, m_controller);
            connect(widget, &CanvasChartWidget::runVisibilityChanged, widget,
                [this, chartId, widget](qds::core::RunId id, bool visible) {
                    ChartRunSession &session = m_chartSessions[chartId];
                    if (visible)
                        session.visibleRunIds.insert(id);
                    else
                        session.visibleRunIds.remove(id);
                    widget->setRunSelection(session.visibleRunIds);
                });
            connect(widget, &CanvasChartWidget::liveVisibilityChanged, widget,
                [this, chartId, widget](bool visible) {
                    m_chartSessions[chartId].liveVisible = visible;
                    widget->setLiveRun(m_simulation->liveRun(), visible);
                });

        }
        widget->setRunSelection(m_chartSessions[chartId].visibleRunIds);
        widget->setLiveRun(m_simulation->liveRun(), m_chartSessions[chartId].liveVisible);
    }
}

void MainWindow::refreshLiveCanvasCharts()
{
    if (!m_simulation || !m_scene)
        return;
    for (QGraphicsItem *graphicsItem : m_scene->items()) {
        auto *chartItem = qobject_cast<ChartItem *>(graphicsItem->toGraphicsObject());
        if (!chartItem)
            continue;
        CanvasChartWidget *widget = chartItem->widget();
        const ChartRunSession session = m_chartSessions.value(chartItem->id());
        widget->setLiveRun(m_simulation->liveRun(), session.liveVisible);
    }
}

void MainWindow::refreshInteractiveCanvas()
{
    QHash<qds::core::EntityId, double> values;
    QSet<qds::core::EntityId> heldIds;
    const bool active = m_simulation && m_simulation->interactiveSimulationEnabled();
    if (active) {
        for (const qds::core::ModelElement &element : m_controller->document().model().elements()) {
            if (!element.dimensions().isEmpty()
                || (element.kind() != qds::core::ElementKind::Stock
                    && element.kind() != qds::core::ElementKind::Variable
                    && element.kind() != qds::core::ElementKind::Flow))
                continue;
            const std::optional<double> value = m_simulation->interactiveCurrentValue(element.id());
            if (value)
                values.insert(element.id(), *value);
            if (m_simulation->isInteractiveCurrentValueHeld(element.id()))
                heldIds.insert(element.id());
        }
    }
    m_scene->setInteractiveSimulationValues(active, values, heldIds);
}

void MainWindow::ensureInteractiveToolBarRow()
{
    if (!m_interactiveToolBar)
        return;
    removeToolBarBreak(m_interactiveToolBar);
    insertToolBarBreak(m_interactiveToolBar);
}

void MainWindow::updateInteractiveControls()
{
    const bool active = m_simulation && m_simulation->interactiveSimulationEnabled();
    const quint64 current = m_simulation ? m_simulation->interactiveCurrentStep() : 0;
    const quint64 total = m_simulation ? m_simulation->interactiveTotalSteps() : 0;
    if (m_interactiveBackwardAction)
        m_interactiveBackwardAction->setEnabled(active && current > 0);
    if (m_interactiveForwardAction)
        m_interactiveForwardAction->setEnabled(active && current < total);
    if (m_interactiveForwardEndAction)
        m_interactiveForwardEndAction->setEnabled(active && current < total);
    if (m_interactiveStepLabel)
        m_interactiveStepLabel->setText(tr("%1 / %2").arg(current).arg(total));
}

void MainWindow::refreshCanvasCharts(qds::core::EntityId target)
{
    reconcileChartSessions();
    refreshCanvasChartWidgets(target);
}

void MainWindow::runSimulation()
{
    const QString name = m_runName->currentText().trimmed();
    const bool overwrite = m_simulation->hasRunName(name);
    if (overwrite) {
        const auto choice = QMessageBox::question(this, tr("Overwrite run"),
            tr("Run '%1' already exists. Overwrite its dataset?").arg(name));
        if (choice != QMessageBox::Yes)
            return;
    }
    m_simulation->start(name, overwrite,
        m_controller->nativePath().isEmpty() ? QString() : QFileInfo(m_controller->nativePath()).absolutePath());
}

bool MainWindow::currentViewHasGraph() const
{
    if (!m_controller)
        return false;
    for (const qds::core::DocumentElement *element
        : m_controller->document().view(m_controller->activeViewId()).projectedElements()) {
        if (element->kind() != qds::core::ElementKind::Chart)
            continue;
        const auto *chart = static_cast<const qds::core::ChartDefinition *>(element);
        if (chart->data().type == qds::core::ChartDefinition::Type::Graph)
            return true;
    }
    return false;
}

void MainWindow::positionResultsDialogAvoidingSliders()
{
    if (!m_resultsDialog || !m_view)
        return;
    QVector<QRect> obstacles;
    const QWidgetList widgets = QApplication::allWidgets();
    for (QWidget *widget : widgets) {
        if (!qobject_cast<ModelParameterControl *>(widget) && !qobject_cast<SliderGroupWidget *>(widget))
            continue;
        QGraphicsProxyWidget *proxy = widget->graphicsProxyWidget();
        if (!proxy || proxy->scene() != m_scene || !widget->isVisible())
            continue;
        obstacles.push_back(QRect(widget->mapToGlobal(QPoint(0, 0)), widget->size()));
    }
    QScreen *screen = QGuiApplication::screenAt(m_view->mapToGlobal(m_view->rect().center()));
    if (!screen)
        screen = QGuiApplication::primaryScreen();
    if (!screen)
        return;
    const QRect available = screen->availableGeometry();
    const QSize dialogSize = m_resultsDialog->size().boundedTo(available.size());
    const int right = available.right() - dialogSize.width() + 1;
    const int bottom = available.bottom() - dialogSize.height() + 1;
    QVector<QPoint> candidates {clampedDialogPosition(m_resultsDialog->pos(), available, right, bottom),
        clampedDialogPosition(QPoint(right, available.top()), available, right, bottom),
        clampedDialogPosition(QPoint(available.left(), available.top()), available, right, bottom),
        clampedDialogPosition(QPoint(right, bottom), available, right, bottom),
        clampedDialogPosition(QPoint(available.left(), bottom), available, right, bottom)};
    QPoint best = candidates.first();
    qint64 bestOverlap = std::numeric_limits<qint64>::max();
    for (const QPoint &candidate : candidates) {
        const QRect rectangle(candidate, dialogSize);
        qint64 overlap = 0;
        for (const QRect &obstacle : obstacles) {
            const QRect intersection = rectangle.intersected(obstacle);
            overlap += static_cast<qint64>(intersection.width()) * intersection.height();
        }
        if (overlap < bestOverlap) {
            bestOverlap = overlap;
            best = candidate;
        }
        if (overlap == 0)
            break;
    }
    m_resultsDialog->resize(dialogSize);
    m_resultsDialog->move(best);
}

void MainWindow::showAutomaticSimulationResults()
{
    if (!m_resultsDialog || currentViewHasGraph())
        return;
    const bool hidden = !m_resultsDialog->isVisible();
    if (hidden)
        positionResultsDialogAvoidingSliders();
    showSimulationResults(SimulationResultView::Graph);
}

void MainWindow::showSimulationResults(SimulationResultView view)
{
    if (!m_resultsDialog || !m_results)
        return;
    m_resultsDialog->show();
    if (view == SimulationResultView::Graph)
        m_results->showGraph();
    else if (view == SimulationResultView::Table)
        m_results->showTable();
    else if (view == SimulationResultView::CausesStrip)
        m_results->showCausesStrip();
    else
        m_results->showRunsCompare();
    m_resultsDialog->raise();
    m_resultsDialog->activateWindow();
}

void MainWindow::openSimulationSettings()
{
    if (m_editingLocked)
        return;
    SettingsDialog dialog(this);
    dialog.setWindowTitle(tr("Simulation settings"));
    dialog.addPage(new SimulationTimeBoundsPage(m_controller));
    dialog.addPage(new SimulationIntegrationPage(m_controller));
    dialog.addPage(new SimulationInteractivePage(m_controller));
    dialog.addPage(new SimulationParametersPage(m_controller));
    dialog.addPage(new SimulationRandomPage(m_controller));
    dialog.addPage(new SimulationResultsPage(m_simulation));
    connect(&dialog, &SettingsDialog::aboutToApplyPages, &dialog, [controller = m_controller]() {
        controller->undoStack().beginMacro(QObject::tr("Edit simulation settings"));
    });
    connect(&dialog, &SettingsDialog::pagesApplied, &dialog, [controller = m_controller](bool) {
        controller->undoStack().endMacro();
    });
    dialog.exec();
}

void MainWindow::showSensitivity()
{
    if (m_simulation->isBusy())
        return;
    SensitivityTargetDialog targetDialog(m_controller->document(), m_scene->selectedElementIds(), this);
    if (targetDialog.exec() != QDialog::Accepted)
        return;
    const QVector<qds::core::EntityId> targets = targetDialog.selectedTargets();
    if (!m_sensitivityDialog) {
        m_sensitivityDialog = new SensitivityDialog(this);
        connect(m_sensitivityDialog, &SensitivityDialog::cancelRequested,
            m_simulation, &SimulationController::cancel);
    }
    m_sensitivityDialog->start(m_controller->document(), targets);
    m_sensitivityDialog->show();
    m_sensitivityDialog->raise();
    m_sensitivityDialog->activateWindow();
    if (!m_simulation->startSensitivity(targets,
            m_controller->nativePath().isEmpty() ? QString() : QFileInfo(m_controller->nativePath()).absolutePath()))
        m_sensitivityDialog->close();
}

void MainWindow::showMonteCarlo()
{
    if (m_simulation->isBusy())
        return;
    if (!m_monteCarloDialog)
        m_monteCarloDialog = new MonteCarloDialog(m_controller, m_simulation, this);
    m_monteCarloDialog->show();
    m_monteCarloDialog->raise();
    m_monteCarloDialog->activateWindow();
}

void MainWindow::showCausesTree()
{
    if (const qds::core::ModelElement *element = m_scene->selectedModelElement())
        showCausalAnalysisDialog(new CausalAnalysisDialog(m_controller, CausalAnalysisDialog::Mode::Causes, element->id(), this));
}

void MainWindow::showUsesTree()
{
    if (const qds::core::ModelElement *element = m_scene->selectedModelElement())
        showCausalAnalysisDialog(new CausalAnalysisDialog(m_controller, CausalAnalysisDialog::Mode::Uses, element->id(), this));
}

void MainWindow::showCausalChain()
{
    const qds::core::ModelElement *element = m_scene->selectedModelElement();
    showCausalChainDialog(new CausalChainDialog(m_controller, element ? element->id() : qds::core::EntityId(0), this));
}

void MainWindow::showLoopAnalysis()
{
    const qds::core::ModelElement *element = m_scene->selectedModelElement();
    showLoopAnalysisDialog(new LoopAnalysisDialog(m_controller, element ? element->id() : qds::core::EntityId(0), m_scene, this));
}

void MainWindow::showCausalAnalysisDialog(CausalAnalysisDialog *dialog)
{
    if (m_causalAnalysisDialog)
        m_causalAnalysisDialog->close();
    m_causalAnalysisDialog = dialog;
    connect(dialog, &CausalAnalysisDialog::entityActivated, this, [this](qds::core::EntityId id) {
        activateElement(id);
    });
    dialog->show();
    dialog->raise();
    dialog->activateWindow();
}

void MainWindow::showCausalChainDialog(CausalChainDialog *dialog)
{
    if (m_causalChainDialog)
        m_causalChainDialog->close();
    m_causalChainDialog = dialog;
    connect(dialog, &CausalChainDialog::entityActivated, this, [this](qds::core::EntityId id) {
        activateElement(id);
    });
    dialog->show();
    dialog->raise();
    dialog->activateWindow();
}

void MainWindow::showLoopAnalysisDialog(LoopAnalysisDialog *dialog)
{
    if (m_loopAnalysisDialog)
        m_loopAnalysisDialog->close();
    m_loopAnalysisDialog = dialog;
    connect(dialog, &LoopAnalysisDialog::highlightRequested, this, [this, dialog](const QVector<qds::core::LoopLink> &links) {
        dialog->setCanvasMessage(m_scene->highlightCausalLinks(links));
    });
    connect(dialog, &LoopAnalysisDialog::loopSelectionRequested, this, [this, dialog](const qds::core::ModelLoop &loop) {
        QString message;
        if (m_scene->selectLoop(loop, &message))
            m_view->fitSelection();
        dialog->setCanvasMessage(message);
    });
    connect(dialog, &LoopAnalysisDialog::linkSelectionRequested, this, [this, dialog](const qds::core::LoopLink &link) {
        QString message;
        if (m_scene->selectLoopLink(link, &message))
            m_view->fitSelection();
        dialog->setCanvasMessage(message);
    });
    connect(dialog, &LoopAnalysisDialog::highlightCleared, m_scene, &DiagramScene::clearLinkHighlights);
    connect(dialog, &QObject::destroyed, m_scene, &DiagramScene::clearLinkHighlights);
    dialog->show();
    dialog->raise();
    dialog->activateWindow();
}

void MainWindow::openAppSettings()
{
    SettingsDialog dialog(this);
    auto *appearance = new AppearanceSettingsPage;
    connect(appearance, &AppearanceSettingsPage::applied, this, &MainWindow::applyAppearanceSettings);
    dialog.addPage(appearance);
    dialog.addPage(new EditingSettingsPage);
    auto *session = new SessionSettingsPage;
    connect(session, &SessionSettingsPage::autoSaveChanged, this, &MainWindow::setAutoSaveEnabled);
    dialog.addPage(session);
    dialog.exec();
}

void MainWindow::showDocumentation(DocumentationKind kind)
{
    QString error;
    if (!openDocumentation(kind, &error))
        QMessageBox::warning(this, tr("Documentation"), error);
}

void MainWindow::showAbout()
{
    AboutDialog dialog(this);
    dialog.exec();
}

void MainWindow::setAutoSaveEnabled(bool enabled)
{
    m_autoSaveEnabled = enabled;
    if (m_autoSaveTimer) {
        if (m_autoSaveEnabled)
            m_autoSaveTimer->start(10000);
        else
            m_autoSaveTimer->stop();
    }
}

void MainWindow::applyAppearanceSettings(const AppearanceSettings &settings)
{
    QFont font(settings.fontFamily);
    font.setPixelSize(settings.fontPixelSize);
    QApplication::setFont(font);
    for (QDockWidget *dock : findChildren<QDockWidget *>())
        dock->setFont(font);
    for (QToolBar *toolBar : findChildren<QToolBar *>())
        toolBar->setIconSize(settings.iconSize());
    for (TimeSeriesChartWidget *chart : findChildren<TimeSeriesChartWidget *>())
        chart->refreshAppearance();
    m_scene->refreshAppearance();
}

void MainWindow::updateSimulationControls()
{
    const bool busy = m_simulation->isBusy();
    const bool interactive = m_simulation->interactiveSimulationEnabled();
    if (m_runAction)
        m_runAction->setEnabled(!busy && !interactive);
    if (m_cancelAction)
        m_cancelAction->setEnabled(busy || m_simulation->liveSimulationEnabled() || interactive);
    if (m_liveSimulationAction)
        m_liveSimulationAction->setEnabled(!interactive && (!busy || m_simulation->liveSimulationEnabled()));
    if (m_interactiveSimulationAction)
        m_interactiveSimulationAction->setEnabled(!busy && !m_simulation->liveSimulationEnabled());
    if (m_assertionCheckingAction)
        m_assertionCheckingAction->setEnabled(!busy && !interactive && !m_simulation->liveSimulationEnabled());
    if (m_snapshotAction) {
        const bool liveSnapshot = m_simulation->liveSimulationEnabled() && m_simulation->liveRun()
            && m_simulation->liveRun()->status() == qds::core::SimulationRunStatus::Completed;
        const bool interactiveSnapshot = interactive && m_simulation->interactiveTotalSteps()
            == m_simulation->interactiveCurrentStep();
        m_snapshotAction->setEnabled(liveSnapshot || interactiveSnapshot);
    }
    if (m_sensitivityAction)
        m_sensitivityAction->setEnabled(!busy && !interactive && hasSensitivitySelection(*m_scene, m_controller->document()));
    if (m_monteCarloAction)
        m_monteCarloAction->setEnabled(!busy && !interactive);
    updateInteractiveControls();
    updateEditingControls();
}

void MainWindow::setEditingLocked(bool locked)
{
    if (!locked && (m_simulation->isBusy() || m_simulation->liveSimulationEnabled()
            || m_simulation->interactiveSimulationEnabled())) {
        updateEditingControls();
        return;
    }
    m_editingLocked = locked;
    m_scene->setEditingLocked(locked);
    updateEditingControls();
}

void MainWindow::updateEditingControls()
{
    for (QAction *action : m_editingActions)
        action->setEnabled(!m_editingLocked);
    for (QAction *action : m_creationToolActions)
        action->setEnabled(!m_editingLocked);
    if (m_undoAction)
        m_undoAction->setEnabled(!m_editingLocked && m_controller->undoStack().canUndo());
    if (m_redoAction)
        m_redoAction->setEnabled(!m_editingLocked && m_controller->undoStack().canRedo());
    if (m_simulationSettingsAction)
        m_simulationSettingsAction->setEnabled(!m_editingLocked);
    if (m_recentMenu)
        m_recentMenu->setEnabled(!m_editingLocked && !m_recentFiles.files().isEmpty());
    if (QAction *formula = findChild<QAction *>(QStringLiteral("formulaEditorAction"))) {
        const qds::core::ModelElement *element = m_scene->selectedModelElement();
        formula->setEnabled(element && m_controller->canEditFromCanvas(element->id()));
    }
    const QVector<qds::core::EntityId> selection = m_scene->selectedElementIds();
    if (QAction *display = findChild<QAction *>(QStringLiteral("displayPropertiesAction"))) {
        display->setEnabled(!m_editingLocked && selection.size() == 1
            && !dynamic_cast<RoutedItem *>(m_scene->item(selection.front()))
            && m_controller->canEditFromCanvas(selection.front()));
    }
    bool hasModelSelection = false;
    for (qds::core::EntityId id : selection) {
        if (dynamic_cast<const qds::core::ModelElement *>(m_controller->document().find(id)))
            hasModelSelection = true;
    }
    if (QAction *remove = findChild<QAction *>(QStringLiteral("deleteFromModelAction")))
        remove->setEnabled(!m_editingLocked && hasModelSelection);
    if (QMenu *copyMenu = findChild<QMenu *>(QStringLiteral("addToViewMenu")))
        copyMenu->setEnabled(!m_editingLocked && !selection.isEmpty() && m_controller->document().views().size() > 1);
    if (m_lockAction) {
        const QSignalBlocker blocker(m_lockAction);
        m_lockAction->setChecked(m_editingLocked);
        m_lockAction->setText(m_editingLocked ? tr("Unlock model") : tr("Lock model"));
        m_lockAction->setEnabled(!m_simulation->isBusy() && !m_simulation->liveSimulationEnabled());
    }
}

void MainWindow::updateRunNameChoices()
{
    const QString current = m_runName->currentText();
    const QSignalBlocker blocker(m_runName);
    m_runName->clear();
    for (const SimulationRun &run : m_simulation->runs())
        m_runName->addItem(run.name());
    m_runName->setCurrentText(current);
}

QString MainWindow::nextAvailableRunName() const
{
    int number = 1;
    while (m_simulation->hasRunName(QStringLiteral("Run%1").arg(number)))
        ++number;
    return QStringLiteral("Run%1").arg(number);
}

void MainWindow::updateIssueList(const QVector<qds::core::ModelIssue> &issues, const QString &emptyMessage)
{
    m_assertionIssuesVisible = false;
    if (!m_issueList)
        return;
    m_issueList->clear();
    for (const qds::core::ModelIssue &issue : issues) {
        auto *item = new QListWidgetItem(issueText(m_controller->document(), issue), m_issueList);
        item->setData(Qt::UserRole, static_cast<qulonglong>(issueEntityId(m_controller->document(), issue)));
        if (m_controller->document().findAssertion(issue.elementNameKey))
            item->setData(Qt::UserRole + 1, issue.elementNameKey);
    }
    if (issues.isEmpty() && !emptyMessage.isEmpty()) {
        auto *item = new QListWidgetItem(emptyMessage, m_issueList);
        item->setFlags(Qt::ItemIsEnabled);
    }
}

void MainWindow::presentIssues(const QVector<qds::core::ModelIssue> &issues, const QString &emptyMessage)
{
    updateIssueList(issues, emptyMessage);
    if (!m_issueList)
        return;
    if (!issues.isEmpty()) {
        m_issueList->setCurrentRow(0);
        statusBar()->clearMessage();
    } else if (!emptyMessage.isEmpty()) {
        statusBar()->showMessage(emptyMessage, 5000);
    }
    if (QDockWidget *dock = qobject_cast<QDockWidget *>(m_issueList->parentWidget())) {
        dock->show();
        dock->raise();
    }
}

void MainWindow::presentAssertionIssues(const QVector<qds::core::ModelIssue> &issues, const QString &runName)
{
    presentIssues(issues);
    if (!m_issueList)
        return;
    for (int row = 0; row < m_issueList->count(); ++row) {
        QListWidgetItem *item = m_issueList->item(row);
        item->setText(tr("Run %1: %2").arg(runName, item->text()));
    }
    m_assertionIssuesVisible = true;
    statusBar()->showMessage(tr("Simulation assertions failed"), 10000);
}

void MainWindow::showCompilationIssues(const QVector<qds::core::ModelIssue> &issues)
{
    presentIssues(issues);
    statusBar()->showMessage(tr("Simulation compilation failed"), 10000);
}

void MainWindow::newFile()
{
    if (m_editingLocked)
        return;
    if (!maybeSave())
        return;
    m_controller->createBlank();
    setCurrentFile(QString(), nextUntitledTitle());
}

void MainWindow::open()
{
    if (!maybeSave())
        return;
    const QString fileName = QFileDialog::getOpenFileName(
        this,
        tr("Open model"),
        QString(),
        tr("All supported models (*.qds *.xmile *.xml *.mdl);;QDS documents (*.qds);;XMILE models (*.xmile *.xml);;Vensim models (*.mdl);;All files (*)"));
    if (!fileName.isEmpty())
        openFile(fileName);
}

bool MainWindow::save()
{
    return m_controller->nativePath().isEmpty() ? saveAs() : saveFile(m_controller->nativePath());
}

bool MainWindow::saveAs()
{
    QString fileName = QFileDialog::getSaveFileName(
        this,
        tr("Save QDS document"),
        m_controller->nativePath().isEmpty() ? m_documentTitle + QStringLiteral(".qds") : m_controller->nativePath(),
        tr("QDS documents (*.qds);;All files (*)"));
    if (fileName.isEmpty())
        return false;
    if (QFileInfo(fileName).suffix().isEmpty())
        fileName += QStringLiteral(".qds");
    return saveFile(fileName);
}

bool MainWindow::exportXmile()
{
    QString fileName = QFileDialog::getSaveFileName(
        this,
        tr("Export XMILE model"),
        QString(),
        tr("XMILE models (*.xmile);;All files (*)"));
    if (fileName.isEmpty())
        return false;
    if (QFileInfo(fileName).suffix().isEmpty())
        fileName += QStringLiteral(".xmile");
    QString error;
    if (!m_controller->exportXmile(fileName, m_controller->activeViewId(), &error)) {
        QMessageBox::warning(this, tr("Export failed"), error);
        return false;
    }
    statusBar()->showMessage(tr("Exported %1").arg(QFileInfo(fileName).fileName()), 5000);
    for (const qds::core::DocumentElement &element : m_controller->document().elements()) {
        if (element.kind() == qds::core::ElementKind::Chart || element.kind() == qds::core::ElementKind::SliderGroup) {
            QMessageBox::information(this, tr("Export XMILE"),
                tr("Canvas charts and parameter panels are view-specific and are not included in the XMILE export."));
            break;
        }
    }
    return true;
}

bool MainWindow::exportPng()
{
    QString fileName = QFileDialog::getSaveFileName(
        this,
        tr("Export PNG image"),
        QString(),
        tr("PNG images (*.png);;All files (*)"));
    if (fileName.isEmpty())
        return false;
    if (QFileInfo(fileName).suffix().isEmpty())
        fileName += QStringLiteral(".png");
    return exportPng(fileName);
}

bool MainWindow::exportPng(const QString &fileName)
{
    if (!m_scene->renderImage().save(fileName, "PNG")) {
        QMessageBox::warning(this, tr("Export failed"), tr("Could not write the PNG image."));
        return false;
    }
    statusBar()->showMessage(tr("Exported %1").arg(QFileInfo(fileName).fileName()), 5000);
    return true;
}

void MainWindow::copyPng()
{
    const QImage image = m_scene->renderImage(true);
    if (image.isNull()) {
        statusBar()->showMessage(tr("Select one or more elements to copy as PNG"), 5000);
        return;
    }
    QApplication::clipboard()->setImage(image);
}

bool MainWindow::saveFile(const QString &fileName)
{
    QString error;
    if (!m_controller->save(fileName, currentWorkspace(), &error, true)) {
        QMessageBox::warning(this, tr("Save failed"), error);
        return false;
    }
    setCurrentFile(fileName);
    m_simulation->documentSaved(fileName);
    m_recentFiles.add(fileName);
    updateRecentFiles();
    QFile::remove(recoveryFileName());
    statusBar()->showMessage(tr("Saved %1").arg(QFileInfo(fileName).fileName()), 5000);
    return true;
}

bool MainWindow::maybeSave()
{
    if (!m_controller->isDirty())
        return true;
    const QMessageBox::StandardButton choice = QMessageBox::warning(
        this,
        tr("Unsaved changes"),
        tr("The current model has been modified. Save it?"),
        QMessageBox::Save | QMessageBox::Discard | QMessageBox::Cancel,
        QMessageBox::Save);
    if (choice == QMessageBox::Save)
        return save();
    return choice == QMessageBox::Discard;
}

void MainWindow::setCurrentFile(const QString &fileName, const QString &documentTitle)
{
    m_documentTitle = fileName.isEmpty() ? documentTitle : QFileInfo(fileName).completeBaseName();
    setWindowTitle(tr("%1[*] - ZhiChangSim %2").arg(m_documentTitle, QStringLiteral(QDS_APPLICATION_VERSION)));
}

QString MainWindow::nextUntitledTitle()
{
    static int number = 0;
    return tr("Untitled %1").arg(++number);
}

void MainWindow::setDirty(bool dirty)
{
    setWindowModified(dirty);
}

void MainWindow::setTool(DiagramScene::Tool tool)
{
    if (m_editingLocked && tool != DiagramScene::Tool::Select)
        return;
    m_scene->setTool(tool);
    m_view->setDragMode(tool == DiagramScene::Tool::Select ? QGraphicsView::RubberBandDrag : QGraphicsView::NoDrag);
    switch (tool) {
    case DiagramScene::Tool::Select:
        statusBar()->showMessage(tr("Drag to move, rubber-band to select, Delete to remove"));
        break;
    case DiagramScene::Tool::AddStock:
        statusBar()->showMessage(tr("Click on the canvas to create a stock"));
        break;
    case DiagramScene::Tool::AddFlow:
        statusBar()->showMessage(tr("Drag from a stock, cloud, or blank point to create a flow"));
        break;
    case DiagramScene::Tool::AddVariable:
        statusBar()->showMessage(tr("Click on the canvas to create a variable"));
        break;
    case DiagramScene::Tool::AddCloud:
        statusBar()->showMessage(tr("Click on the canvas to create a source/sink cloud"));
        break;
    case DiagramScene::Tool::AddComment:
        statusBar()->showMessage(tr("Click on the canvas to create a comment"));
        break;
    case DiagramScene::Tool::AddLoop:
        statusBar()->showMessage(tr("Click on the canvas to create a loop identifier"));
        break;
    case DiagramScene::Tool::AddChart:
        statusBar()->showMessage(tr("Click on the canvas to create a chart"));
        break;
    case DiagramScene::Tool::AddSliderGroup:
        statusBar()->showMessage(tr("Click on the canvas to create a parameter panel"));
        break;
    case DiagramScene::Tool::Connect:
        statusBar()->showMessage(tr("Drag from source to target to create an arrow; right-click to cancel"));
        break;
    }
}

void MainWindow::updateRecentFiles()
{
    if (!m_recentMenu)
        return;
    m_recentMenu->clear();
    for (const QString &fileName : m_recentFiles.files()) {
        QAction *action = new QAction(actionIcon("open"), QFileInfo(fileName).fileName(), m_recentMenu);
        action->setToolTip(fileName);
        connect(action, &QAction::triggered, this, [this, fileName]() {
            if (maybeSave())
                openFile(fileName);
        });
        m_recentMenu->addAction(action);
    }
    m_recentMenu->setEnabled(!m_editingLocked && !m_recentFiles.files().isEmpty());
    QSettings settings;
    settings.setValue(QStringLiteral("recentFiles"), m_recentFiles.files());
}

QString MainWindow::recoveryFileName() const
{
    return QStandardPaths::writableLocation(QStandardPaths::AppDataLocation) + QStringLiteral("/recovery.qds");
}

void MainWindow::autoSave()
{
    if (!m_autoSaveEnabled || !m_controller->isDirty())
        return;
    const QString path = recoveryFileName();
    if (!QDir().mkpath(QFileInfo(path).absolutePath()))
        return;
    QString error;
    if (!qds::io::DocumentFile::save(path, m_controller->document(), currentWorkspace(), &error))
        statusBar()->showMessage(tr("Auto-save failed: %1").arg(error), 5000);
}

void MainWindow::offerRecovery()
{
    if (m_editingLocked)
        return;
    const QString path = recoveryFileName();
    if (!QFile::exists(path))
        return;
    const auto choice = QMessageBox::question(
        this, tr("Restore model"), tr("An auto-saved copy from the previous session was found. Restore it?"));
    if (choice != QMessageBox::Yes)
        return;
    qds::core::Document document;
    qds::io::Workspace workspace;
    QString error;
    if (!qds::io::DocumentFile::open(path, document, workspace, &error)) {
        QMessageBox::warning(this, tr("Restore failed"), error);
        return;
    }
    m_controller->restoreDocument(std::move(document), workspace, true);
    applyWorkspace(m_controller->workspace());
    setCurrentFile(QString(), nextUntitledTitle());
}


void MainWindow::refreshValidation()
{
    updateIssueList(qds::core::validateDocument(m_controller->document()));
}
