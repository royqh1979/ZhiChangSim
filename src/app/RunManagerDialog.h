#pragma once

#include "SimulationController.h"

#include <QDialog>
#include <QIcon>
#include <QPointer>

class QLabel;
class QAction;
class QLineEdit;
class QToolBar;
class QTreeWidget;
class QTreeWidgetItem;

class LoadRunsDialog : public QDialog
{
    Q_OBJECT

public:
    explicit LoadRunsDialog(SimulationController *controller, QWidget *parent = nullptr);
    QVector<RunId> selectedRunIds() const;

private:
    void refresh();
    void applyFilter();
    void updateButtons();

    QPointer<SimulationController> m_controller;
    QLineEdit *m_filter;
    QTreeWidget *m_runs;
    QAction *m_loadAction;
};

class RunManagerDialog : public QDialog
{
    Q_OBJECT

public:
    explicit RunManagerDialog(SimulationController *controller, QWidget *parent = nullptr);

private:
    QAction *addToolAction(const QIcon &icon, const QString &text, const QString &name);
    void refresh();
    void updateButtons();
    QVector<RunCatalogEntry> selectedEntries() const;
    void loadRuns();
    void unloadRuns();
    void reloadRuns();
    void renameRun();
    void deleteRuns();
    void openResultsFolder();
    void showBatchResult(int succeeded, int failed);

    QPointer<SimulationController> m_controller;
    QToolBar *m_toolBar;
    QLabel *m_directory;
    QTreeWidget *m_runs;
    QLabel *m_status;
    QAction *m_load;
    QAction *m_unload;
    QAction *m_reload;
    QAction *m_rename;
    QAction *m_delete;
    bool m_batch = false;
};
