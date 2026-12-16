#pragma once

#include "DiagramScene.h"
#include "RecentFiles.h"
#include <core/Validation.h>
#include <io/DocumentFile.h>

#include <QColor>
#include <QHash>
#include <QMainWindow>
#include <QPointer>
#include <QSet>

class QAction;
class QDialog;
class QActionGroup;
class QCloseEvent;
class QComboBox;
class QDockWidget;
class QLabel;
class QLineEdit;
class QListWidget;
class QMenu;
class QTimer;
class QToolBar;
class QToolButton;
class QSpinBox;
class QTabBar;
class DiagramView;
class DocumentController;
class MonteCarloDialog;
class CausalAnalysisDialog;
class CausalChainDialog;
class LoopAnalysisDialog;
class SimulationController;
class SimulationResultsWidget;
class SensitivityDialog;
struct AppearanceSettings;

class MainWindow : public QMainWindow
{
    Q_OBJECT

public:
    explicit MainWindow(QWidget *parent = nullptr);
    ~MainWindow() override;
    bool openFile(const QString &fileName);
    bool exportPng(const QString &fileName);
    void copyPng();
    bool saveFile(const QString &fileName);
    void offerRecovery();

protected:
    void closeEvent(QCloseEvent *event) override;
    void dragEnterEvent(QDragEnterEvent *event) override;
    void dropEvent(QDropEvent *event) override;

private:
    void createActions();
    QAction *addToolAction(QActionGroup *toolGroup, QMenu *editMenu, QToolBar *editToolBar,
        const QString &text, DiagramScene::Tool tool, const char *iconName);
    void addAlignAction(QMenu *editMenu, const QString &text, Qt::Alignment alignment, const char *iconName);
    void addViewAction(QMenu *viewMenu, const QString &text, const QKeySequence &shortcut,
        void (DiagramView::*method)(), const char *iconName);
    void addRouteMode(QMenu *routeMenu, const QString &text, qds::core::RouteMode mode, const char *iconName);
    void createDockWidgets();
    void createViewTabs();
    void refreshViewTabs();
    void switchActiveView(qds::core::ViewId id);
    void showViewTabMenu(const QPoint &position);
    void renameView(qds::core::ViewId id);
    void deleteView(qds::core::ViewId id);
    void moveViewTab(int from, int to);
    void updateViewActions(qds::core::ViewId target = 0);
    void toggleCanvasMaximized();
    void duplicateViewWorkspace(qds::core::ViewId source, qds::core::ViewId copy);
    void cycleView(int delta);
    void activateElement(qds::core::EntityId id);
    qds::io::ViewWorkspace captureViewWorkspace(qds::core::ViewId id) const;
    void restoreViewWorkspace(qds::core::ViewId id);
    bool editFormula(qds::core::EntityId id);
    void createDefinition(qds::core::ElementKind kind);
    void editLookup(qds::core::EntityId id);
    void editData(qds::core::EntityId id);
    void editMacro(const qds::core::MacroSignature &signature);
    void editAssertion(const QString &nameKey);
    void editDisplayProperties(qds::core::EntityId id);
    void restoreWindowLayout();
    void saveWindowLayout();
    void newFile();
    void open();
    bool save();
    bool saveAs();
    bool exportXmile();
    bool exportPng();
    bool maybeSave();
    void setCurrentFile(const QString &fileName, const QString &documentTitle = QString());
    QString nextUntitledTitle();
    void setDirty(bool dirty);
    void setTool(DiagramScene::Tool tool);
    void setEditingLocked(bool locked);
    void updateEditingControls();
    void refreshValidation();
    void updateIssueList(const QVector<qds::core::ModelIssue> &issues, const QString &emptyMessage = QString());
    void presentIssues(const QVector<qds::core::ModelIssue> &issues, const QString &emptyMessage = QString());
    void presentAssertionIssues(const QVector<qds::core::ModelIssue> &issues, const QString &runName);
    void updateRecentFiles();
    void updateStatusIndicators();
    enum class SimulationResultView {
        Graph,
        Table,
        CausesStrip,
        RunsCompare
    };

    void runSimulation();
    void createCanvasChart();
    void reconcileChartSessions();
    void refreshCanvasChartWidgets(qds::core::EntityId target = 0);
    void refreshLiveCanvasCharts();
    void refreshInteractiveCanvas();
    void updateInteractiveControls();
    void ensureInteractiveToolBarRow();
    void refreshCanvasCharts(qds::core::EntityId target = 0);
    void showSimulationResults(SimulationResultView view);
    void showAutomaticSimulationResults();
    bool currentViewHasGraph() const;
    void positionResultsDialogAvoidingSliders();
    void openSimulationSettings();
    void showSensitivity();
    void showMonteCarlo();
    void showCausesTree();
    void showUsesTree();
    void showCausalChain();
    void showLoopAnalysis();
    void showCausalAnalysisDialog(CausalAnalysisDialog *dialog);
    void showCausalChainDialog(CausalChainDialog *dialog);
    void showLoopAnalysisDialog(LoopAnalysisDialog *dialog);
    void openAppSettings();
    void showAbout();
    void applyAppearanceSettings(const AppearanceSettings &settings);
    void setAutoSaveEnabled(bool enabled);
    void updateSimulationControls();
    void updateRunNameChoices();
    QString nextAvailableRunName() const;
    void showCompilationIssues(const QVector<qds::core::ModelIssue> &issues);
    qds::io::Workspace currentWorkspace();
    void applyWorkspace(const qds::io::Workspace &workspace);
    void autoSave();
    QString recoveryFileName() const;

    DocumentController *m_controller;
    SimulationController *m_simulation;
    SimulationResultsWidget *m_results = nullptr;
    QPointer<SensitivityDialog> m_sensitivityDialog;
    QPointer<MonteCarloDialog> m_monteCarloDialog;
    QPointer<CausalAnalysisDialog> m_causalAnalysisDialog;
    QPointer<CausalChainDialog> m_causalChainDialog;
    QPointer<LoopAnalysisDialog> m_loopAnalysisDialog;
    QDialog *m_resultsDialog = nullptr;
    DiagramScene *m_scene;
    DiagramView *m_view;
    QTabBar *m_viewTabs = nullptr;
    QAction *m_newViewAction = nullptr;
    QAction *m_duplicateViewAction = nullptr;
    QAction *m_renameViewAction = nullptr;
    QAction *m_deleteViewAction = nullptr;
    QVector<QPair<QPointer<QWidget>, bool>> m_canvasWidgetVisibility;
    bool m_canvasMaximized = false;
    qds::core::ViewId m_sceneViewId = qds::core::kDefaultViewId;
    QHash<qds::core::ViewId, qds::io::ViewWorkspace> m_viewWorkspaces;
    QHash<qds::core::ViewId, QVector<qds::core::EntityId>> m_viewSelections;
    struct ChartRunSession {
        QSet<quint64> visibleRunIds;
        QSet<quint64> initializedRunIds;
        bool liveVisible = true;
    };
    QHash<qds::core::EntityId, ChartRunSession> m_chartSessions;
    QListWidget *m_issueList = nullptr;
    bool m_assertionIssuesVisible = false;
    QMenu *m_recentMenu = nullptr;
    QMenu *m_panelsMenu = nullptr;
    QMenu *m_toolbarsMenu = nullptr;
    QAction *m_selectAction = nullptr;
    QAction *m_undoAction = nullptr;
    QAction *m_redoAction = nullptr;
    QTimer *m_autoSaveTimer = nullptr;
    QToolButton *m_zoomIndicator = nullptr;
    QAction *m_runAction = nullptr;
    QAction *m_reloadExternalDataAction = nullptr;
    QAction *m_manageRunsAction = nullptr;
    QAction *m_cancelAction = nullptr;
    QAction *m_liveSimulationAction = nullptr;
    QAction *m_interactiveSimulationAction = nullptr;
    QAction *m_assertionCheckingAction = nullptr;
    QToolBar *m_interactiveToolBar = nullptr;
    QAction *m_interactiveBackwardAction = nullptr;
    QAction *m_interactiveForwardAction = nullptr;
    QAction *m_interactiveForwardEndAction = nullptr;
    QSpinBox *m_interactiveSteps = nullptr;
    QLabel *m_interactiveStepLabel = nullptr;
    bool m_editingLockedBeforeInteractive = false;
    QAction *m_snapshotAction = nullptr;
    QAction *m_simulationSettingsAction = nullptr;
    QAction *m_sensitivityAction = nullptr;
    QAction *m_monteCarloAction = nullptr;
    QAction *m_causesTreeAction = nullptr;
    QAction *m_usesTreeAction = nullptr;
    QAction *m_causalChainAction = nullptr;
    QAction *m_loopAnalysisAction = nullptr;
    QAction *m_lockAction = nullptr;
    QVector<QAction *> m_editingActions;
    QVector<QAction *> m_creationToolActions;
    QComboBox *m_runName = nullptr;
    RecentFiles m_recentFiles;
    QString m_fileName;
    QString m_documentTitle;
    bool m_dirty = false;
    bool m_editingLocked = false;
    bool m_autoSaveEnabled = true;
};
