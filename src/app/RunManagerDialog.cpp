#include "RunManagerDialog.h"

#include "RunInputTooltip.h"
#include "SimulationResultsPage.h"

#include <QAction>
#include <QDialogButtonBox>
#include <QHeaderView>
#include <QInputDialog>
#include <QLabel>
#include <QLineEdit>
#include <QMessageBox>
#include <QSet>
#include <QStyle>
#include <QToolBar>
#include <QTreeWidget>
#include <QTreeWidgetItem>
#include <QVBoxLayout>

namespace {

QString revisionText(RunRevisionStatus status)
{
    if (status == RunRevisionStatus::Current)
        return QObject::tr("Current");
    if (status == RunRevisionStatus::Outdated)
        return QObject::tr("Outdated");
    return QObject::tr("External / Unknown");
}

QTreeWidgetItem *runItem(const RunCatalogEntry &entry, bool checkable, QTreeWidget *parent)
{
    auto *item = new QTreeWidgetItem(parent);
    item->setData(0, Qt::UserRole, static_cast<qulonglong>(entry.id));
    item->setText(0, entry.displayName);
    if (checkable) {
        item->setFlags(item->flags() | Qt::ItemIsUserCheckable);
        item->setCheckState(0, Qt::Unchecked);
    } else {
        item->setFlags(item->flags() & ~Qt::ItemIsUserCheckable);
        item->setText(1, entry.loaded ? QObject::tr("Loaded") : QObject::tr("Not loaded"));
        item->setText(2, revisionText(entry.revisionStatus));
        item->setText(3, entry.diagnostic);
        item->setText(4, entry.filePath.isEmpty() ? QObject::tr("Memory only") : entry.filePath);
    }
    item->setToolTip(0, entry.run
        ? runInputToolTip(*entry.run, nullptr, parent->palette().color(QPalette::Highlight)) : entry.filePath);
    return item;
}

}

LoadRunsDialog::LoadRunsDialog(SimulationController *controller, QWidget *parent)
    : QDialog(parent)
    , m_controller(controller)
    , m_filter(new QLineEdit(this))
    , m_runs(new QTreeWidget(this))
    , m_loadAction(nullptr)
{
    setWindowTitle(tr("Load Runs"));
    resize(760, 480);
    auto *toolBar = new QToolBar(this);
    toolBar->setObjectName(QStringLiteral("loadRunsToolBar"));
    toolBar->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);
    QAction *all = toolBar->addAction(style()->standardIcon(QStyle::SP_ArrowDown), tr("Select All"));
    all->setObjectName(QStringLiteral("selectAllRunsAction"));
    QAction *none = toolBar->addAction(style()->standardIcon(QStyle::SP_ArrowUp), tr("Select None"));
    none->setObjectName(QStringLiteral("selectNoRunsAction"));
    toolBar->addSeparator();
    QAction *cancel = toolBar->addAction(style()->standardIcon(QStyle::SP_DialogCancelButton), tr("Cancel"));
    cancel->setObjectName(QStringLiteral("cancelLoadRunsAction"));
    m_loadAction = toolBar->addAction(style()->standardIcon(QStyle::SP_DialogOpenButton), tr("Load"));
    m_loadAction->setObjectName(QStringLiteral("confirmLoadRunsAction"));
    m_filter->setObjectName(QStringLiteral("loadRunFilter"));
    m_filter->setPlaceholderText(tr("Filter Run files"));
    m_runs->setObjectName(QStringLiteral("loadRunsTable"));
    m_runs->setColumnCount(3);
    m_runs->setHeaderLabels({tr("Name"), tr("File"), tr("Diagnostic")});
    m_runs->setRootIsDecorated(false);
    m_runs->setUniformRowHeights(true);
    m_runs->setSelectionMode(QAbstractItemView::NoSelection);
    m_runs->header()->setStretchLastSection(false);
    m_runs->header()->setSectionResizeMode(0, QHeaderView::Stretch);
    m_runs->header()->setSectionResizeMode(1, QHeaderView::Stretch);
    auto *layout = new QVBoxLayout(this);
    layout->addWidget(toolBar);
    layout->addWidget(m_filter);
    layout->addWidget(m_runs, 1);
    connect(all, &QAction::triggered, this, [this]() {
        for (int index = 0; index < m_runs->topLevelItemCount(); ++index) {
            QTreeWidgetItem *item = m_runs->topLevelItem(index);
            if (!item->isHidden() && (item->flags() & Qt::ItemIsEnabled))
                item->setCheckState(0, Qt::Checked);
        }
    });
    connect(none, &QAction::triggered, this, [this]() {
        for (int index = 0; index < m_runs->topLevelItemCount(); ++index)
            m_runs->topLevelItem(index)->setCheckState(0, Qt::Unchecked);
    });
    connect(cancel, &QAction::triggered, this, &QDialog::reject);
    connect(m_loadAction, &QAction::triggered, this, &QDialog::accept);
    connect(m_filter, &QLineEdit::textChanged, this, &LoadRunsDialog::applyFilter);
    connect(m_runs, &QTreeWidget::itemChanged, this, &LoadRunsDialog::updateButtons);
    refresh();
}

void LoadRunsDialog::refresh()
{
    m_runs->clear();
    if (!m_controller)
        return;
    for (const RunCatalogEntry &entry : m_controller->runEntries()) {
        if (entry.loaded)
            continue;
        QTreeWidgetItem *item = runItem(entry, true, m_runs);
        if (entry.loadFailed)
            item->setFlags(item->flags() & ~Qt::ItemIsEnabled);
        item->setText(1, entry.filePath);
        item->setText(2, entry.diagnostic);
    }
    applyFilter();
    updateButtons();
}

void LoadRunsDialog::applyFilter()
{
    const QString filter = m_filter->text().trimmed();
    for (int index = 0; index < m_runs->topLevelItemCount(); ++index) {
        QTreeWidgetItem *item = m_runs->topLevelItem(index);
        item->setHidden(!filter.isEmpty() && !item->text(0).contains(filter, Qt::CaseInsensitive)
            && !item->text(1).contains(filter, Qt::CaseInsensitive));
    }
}

void LoadRunsDialog::updateButtons()
{
    m_loadAction->setEnabled(!selectedRunIds().isEmpty());
}

QVector<RunId> LoadRunsDialog::selectedRunIds() const
{
    QVector<RunId> ids;
    for (int index = 0; index < m_runs->topLevelItemCount(); ++index) {
        const QTreeWidgetItem *item = m_runs->topLevelItem(index);
        if (item->checkState(0) == Qt::Checked)
            ids.push_back(item->data(0, Qt::UserRole).toULongLong());
    }
    return ids;
}

RunManagerDialog::RunManagerDialog(SimulationController *controller, QWidget *parent)
    : QDialog(parent)
    , m_controller(controller)
    , m_toolBar(new QToolBar(this))
    , m_directory(new QLabel(this))
    , m_runs(new QTreeWidget(this))
    , m_status(new QLabel(this))
{
    setWindowTitle(tr("Manage Runs"));
    resize(980, 560);
    m_toolBar->setObjectName(QStringLiteral("runManagerToolBar"));
    m_toolBar->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);
    m_directory->setObjectName(QStringLiteral("runDirectoryLabel"));
    m_runs->setObjectName(QStringLiteral("runManagerTable"));
    m_status->setObjectName(QStringLiteral("runManagerStatus"));
    m_runs->setColumnCount(5);
    m_runs->setHeaderLabels({tr("Name"), tr("Residency"), tr("State"), tr("Diagnostic"), tr("File")});
    m_runs->setRootIsDecorated(false);
    m_runs->setUniformRowHeights(true);
    m_runs->setSelectionMode(QAbstractItemView::ExtendedSelection);
    m_runs->setSelectionBehavior(QAbstractItemView::SelectRows);
    m_runs->header()->setStretchLastSection(false);
    m_runs->header()->setSectionResizeMode(0, QHeaderView::Stretch);
    m_runs->header()->setSectionResizeMode(4, QHeaderView::Stretch);
    auto *layout = new QVBoxLayout(this);
    layout->addWidget(m_toolBar);
    layout->addWidget(m_directory);
    layout->addWidget(m_runs, 1);
    layout->addWidget(m_status);

    m_load = addToolAction(style()->standardIcon(QStyle::SP_DialogOpenButton), tr("Load..."), QStringLiteral("loadRunsAction"));
    m_unload = addToolAction(style()->standardIcon(QStyle::SP_DialogCloseButton), tr("Unload"), QStringLiteral("unloadRunsAction"));
    m_reload = addToolAction(style()->standardIcon(QStyle::SP_BrowserReload), tr("Reload"), QStringLiteral("reloadRunsAction"));
    m_rename = addToolAction(style()->standardIcon(QStyle::SP_FileDialogDetailedView), tr("Rename..."), QStringLiteral("renameRunAction"));
    m_delete = addToolAction(style()->standardIcon(QStyle::SP_TrashIcon), tr("Delete..."), QStringLiteral("deleteRunsAction"));
    QAction *refreshAction = addToolAction(style()->standardIcon(QStyle::SP_BrowserReload), tr("Refresh"), QStringLiteral("refreshRunsAction"));
    m_toolBar->addSeparator();
    QAction *folder = addToolAction(style()->standardIcon(QStyle::SP_DirOpenIcon), tr("Results Folder..."), QStringLiteral("resultsFolderAction"));
    QAction *close = addToolAction(style()->standardIcon(QStyle::SP_DialogCloseButton), tr("Close"), QStringLiteral("closeRunManagerAction"));
    connect(m_load, &QAction::triggered, this, &RunManagerDialog::loadRuns);
    connect(m_unload, &QAction::triggered, this, &RunManagerDialog::unloadRuns);
    connect(m_reload, &QAction::triggered, this, &RunManagerDialog::reloadRuns);
    connect(m_rename, &QAction::triggered, this, &RunManagerDialog::renameRun);
    connect(m_delete, &QAction::triggered, this, &RunManagerDialog::deleteRuns);
    connect(refreshAction, &QAction::triggered, this, [this]() {
        if (m_controller)
            m_controller->refreshRuns();
        refresh();
    });
    connect(folder, &QAction::triggered, this, &RunManagerDialog::openResultsFolder);
    connect(close, &QAction::triggered, this, &QDialog::accept);
    connect(m_runs, &QTreeWidget::itemSelectionChanged, this, &RunManagerDialog::updateButtons);
    if (m_controller) {
        connect(m_controller, &SimulationController::namedRunsChanged, this, &RunManagerDialog::refresh);
        connect(m_controller, &QObject::destroyed, this, &QDialog::reject);
    }
    refresh();
}

QAction *RunManagerDialog::addToolAction(const QIcon &icon, const QString &text, const QString &name)
{
    QAction *action = m_toolBar->addAction(icon, text);
    action->setObjectName(name);
    action->setToolTip(text);
    return action;
}

void RunManagerDialog::refresh()
{
    if (m_batch)
        return;
    const QVector<RunCatalogEntry> selected = selectedEntries();
    QSet<RunId> selectedIds;
    for (const RunCatalogEntry &entry : selected)
        selectedIds.insert(entry.id);
    m_runs->clear();
    m_directory->setText(m_controller
        ? tr("Directory: %1").arg(m_controller->resultsDirectory().isEmpty()
            ? tr("Memory only") : m_controller->resultsDirectory()) : QString());
    if (m_controller) {
        for (const RunCatalogEntry &entry : m_controller->runEntries()) {
            QTreeWidgetItem *item = runItem(entry, false, m_runs);
            item->setSelected(selectedIds.contains(entry.id));
        }
    }
    updateButtons();
}

void RunManagerDialog::updateButtons()
{
    const QVector<RunCatalogEntry> selected = selectedEntries();
    bool canUnload = false;
    bool canReload = false;
    for (const RunCatalogEntry &entry : selected) {
        canUnload = canUnload || (entry.loaded && !entry.filePath.isEmpty());
        canReload = canReload || !entry.filePath.isEmpty();
    }
    m_unload->setEnabled(canUnload);
    m_reload->setEnabled(canReload);
    m_rename->setEnabled(selected.size() == 1);
    m_delete->setEnabled(!selected.isEmpty());
    m_load->setEnabled(m_controller != nullptr);
}

QVector<RunCatalogEntry> RunManagerDialog::selectedEntries() const
{
    QVector<RunCatalogEntry> result;
    if (!m_controller)
        return result;
    for (QTreeWidgetItem *item : m_runs->selectedItems()) {
        const RunId id = item->data(0, Qt::UserRole).toULongLong();
        for (const RunCatalogEntry &entry : m_controller->runEntries()) {
            if (entry.id == id)
                result.push_back(entry);
        }
    }
    return result;
}

void RunManagerDialog::showBatchResult(int succeeded, int failed)
{
    m_status->setText(tr("%1 succeeded, %2 failed.").arg(succeeded).arg(failed));
}

void RunManagerDialog::loadRuns()
{
    if (!m_controller)
        return;
    LoadRunsDialog dialog(m_controller, this);
    if (dialog.exec() != QDialog::Accepted)
        return;
    int succeeded = 0;
    int failed = 0;
    m_batch = true;
    for (RunId id : dialog.selectedRunIds()) {
        QString error;
        if (m_controller->setRunLoaded(id, true, &error))
            ++succeeded;
        else
            ++failed;
    }
    m_batch = false;
    refresh();
    showBatchResult(succeeded, failed);
}

void RunManagerDialog::unloadRuns()
{
    int succeeded = 0;
    int failed = 0;
    m_batch = true;
    for (const RunCatalogEntry &entry : selectedEntries()) {
        QString error;
        if (entry.loaded && m_controller->setRunLoaded(entry.id, false, &error))
            ++succeeded;
        else
            ++failed;
    }
    m_batch = false;
    refresh();
    showBatchResult(succeeded, failed);
}

void RunManagerDialog::reloadRuns()
{
    int succeeded = 0;
    int failed = 0;
    m_batch = true;
    for (const RunCatalogEntry &entry : selectedEntries()) {
        QString error;
        if (!entry.filePath.isEmpty() && m_controller->reloadRun(entry.id, &error))
            ++succeeded;
        else
            ++failed;
    }
    m_batch = false;
    refresh();
    showBatchResult(succeeded, failed);
}

void RunManagerDialog::renameRun()
{
    const QVector<RunCatalogEntry> selected = selectedEntries();
    if (selected.size() != 1)
        return;
    bool accepted = false;
    const QString name = QInputDialog::getText(this, tr("Rename Run"), tr("Run name:"),
        QLineEdit::Normal, selected.front().displayName, &accepted);
    if (!accepted)
        return;
    QString error;
    if (!m_controller->renameRun(selected.front().id, name, &error))
        m_status->setText(error);
    refresh();
}

void RunManagerDialog::deleteRuns()
{
    const QVector<RunCatalogEntry> selected = selectedEntries();
    if (selected.isEmpty())
        return;
    QStringList paths;
    QVector<RunId> ids;
    for (const RunCatalogEntry &entry : selected) {
        ids.push_back(entry.id);
        paths.push_back(entry.filePath.isEmpty() ? tr("Memory only: %1").arg(entry.displayName) : entry.filePath);
    }
    const auto answer = QMessageBox::warning(this, tr("Delete Runs"),
        tr("Delete %1 selected Run entries?\n\n%2").arg(selected.size()).arg(paths.join('\n')),
        QMessageBox::Yes | QMessageBox::Cancel, QMessageBox::Cancel);
    if (answer != QMessageBox::Yes)
        return;
    const QVector<RunOperationResult> results = m_controller->deleteRuns(ids);
    int succeeded = 0;
    int failed = 0;
    for (const RunOperationResult &result : results) {
        if (result.success)
            ++succeeded;
        else
            ++failed;
    }
    refresh();
    showBatchResult(succeeded, failed);
}

void RunManagerDialog::openResultsFolder()
{
    if (!m_controller)
        return;
    SettingsDialog dialog(this);
    dialog.setWindowTitle(tr("Run directory"));
    dialog.addPage(new SimulationResultsPage(m_controller));
    dialog.exec();
    refresh();
}
