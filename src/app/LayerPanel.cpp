#include "LayerPanel.h"

#include "DocumentController.h"

#include <QAction>
#include <QHBoxLayout>
#include <QInputDialog>
#include <QLineEdit>
#include <QMessageBox>
#include <QPushButton>
#include <QTreeWidget>
#include <QVBoxLayout>

using namespace qds::core;

namespace {
constexpr int layerIdRole = Qt::UserRole;
}

LayerPanel::LayerPanel(DocumentController *controller, QWidget *parent, QAction *lockAction)
    : QWidget(parent)
    , m_controller(controller)
    , m_lockAction(lockAction)
    , m_tree(new QTreeWidget(this))
    , m_addButton(new QPushButton(tr("Add"), this))
    , m_deleteButton(new QPushButton(tr("Delete"), this))
    , m_renameButton(new QPushButton(tr("Rename"), this))
    , m_upButton(new QPushButton(tr("Move Up"), this))
    , m_downButton(new QPushButton(tr("Move Down"), this))
{
    setObjectName(QStringLiteral("layerPanel"));
    m_tree->setObjectName(QStringLiteral("layerTree"));
    m_tree->setColumnCount(4);
    m_tree->setHeaderLabels({tr("Layer"), tr("Visible"), tr("Selectable"), tr("Locked")});
    m_tree->setRootIsDecorated(false);
    m_tree->setUniformRowHeights(true);
    m_addButton->setObjectName(QStringLiteral("addLayerButton"));
    m_deleteButton->setObjectName(QStringLiteral("deleteLayerButton"));
    m_renameButton->setObjectName(QStringLiteral("renameLayerButton"));
    m_upButton->setObjectName(QStringLiteral("moveLayerUpButton"));
    m_downButton->setObjectName(QStringLiteral("moveLayerDownButton"));

    auto *layout = new QVBoxLayout(this);
    layout->addWidget(m_tree);
    auto *row = new QHBoxLayout;
    row->addWidget(m_addButton);
    row->addWidget(m_deleteButton);
    row->addWidget(m_renameButton);
    layout->addLayout(row);
    auto *ordering = new QHBoxLayout;
    ordering->addWidget(m_upButton);
    ordering->addWidget(m_downButton);
    ordering->addStretch();
    layout->addLayout(ordering);

    connect(m_addButton, &QPushButton::clicked, this, &LayerPanel::addLayer);
    connect(m_deleteButton, &QPushButton::clicked, this, &LayerPanel::deleteSelected);
    connect(m_renameButton, &QPushButton::clicked, this, &LayerPanel::renameSelected);
    connect(m_upButton, &QPushButton::clicked, this, [this]() { moveSelected(-1); });
    connect(m_downButton, &QPushButton::clicked, this, [this]() { moveSelected(1); });
    connect(m_tree, &QTreeWidget::itemChanged, this, &LayerPanel::itemChanged);
    connect(m_tree, &QTreeWidget::currentItemChanged, this,
        [this](QTreeWidgetItem *current, QTreeWidgetItem *) { activateSelected(current); });
    if (m_controller)
        connect(m_controller, &DocumentController::documentChanged, this, &LayerPanel::refresh);
    refresh();
}

LayerId LayerPanel::selectedLayerId() const
{
    const QTreeWidgetItem *item = m_tree->currentItem();
    return item ? item->data(0, layerIdRole).toULongLong() : 0;
}

void LayerPanel::refresh()
{
    m_refreshing = true;
    const LayerId selected = m_controller ? m_controller->activeLayerId() : kDefaultLayerId;
    m_tree->setUpdatesEnabled(false);
    for (auto it = m_entries.begin(); it != m_entries.end();) {
        if (m_controller && m_controller->document().diagram().findLayer(it.key())) {
            ++it;
            continue;
        }
        QTreeWidgetItem *item = it.value();
        it = m_entries.erase(it);
        delete item;
    }
    if (m_controller) {
        const auto &layers = m_controller->document().diagram().layers();
        for (int index = 0; index < layers.size(); ++index) {
            const LayerData &layer = layers[index];
            QTreeWidgetItem *item = m_entries.value(layer.id);
            if (!item) {
                item = new QTreeWidgetItem;
                item->setData(0, layerIdRole, static_cast<qulonglong>(layer.id));
                item->setFlags(Qt::ItemIsEnabled | Qt::ItemIsSelectable | Qt::ItemIsUserCheckable);
                m_entries.insert(layer.id, item);
            }
            item->setText(0, layer.name);
            for (int column = 1; column < 4; ++column) {
                const bool checked = column == 1 ? layer.visible : column == 2 ? layer.selectable : layer.locked;
                item->setCheckState(column, checked ? Qt::Checked : Qt::Unchecked);
            }
            const int current = m_tree->indexOfTopLevelItem(item);
            if (current != index) {
                if (current >= 0)
                    m_tree->takeTopLevelItem(current);
                m_tree->insertTopLevelItem(index, item);
            }
            if (layer.id == selected)
                m_tree->setCurrentItem(item);
        }
    }
    m_tree->setUpdatesEnabled(true);
    m_refreshing = false;
    updateButtons();
}

void LayerPanel::updateButtons()
{
    const LayerId id = selectedLayerId();
    const bool locked = m_lockAction && m_lockAction->isChecked();
    const int index = m_controller ? m_controller->document().diagram().layerIndex(id) : -1;
    const int count = m_controller ? m_controller->document().diagram().layers().size() : 0;
    m_addButton->setEnabled(!locked && m_controller);
    m_deleteButton->setEnabled(!locked && id != 0 && id != kDefaultLayerId);
    m_renameButton->setEnabled(!locked && index >= 0);
    m_upButton->setEnabled(!locked && index > 0);
    m_downButton->setEnabled(!locked && index >= 0 && index + 1 < count);
}

void LayerPanel::activateSelected(QTreeWidgetItem *item)
{
    if (!m_refreshing && m_controller && item)
        m_controller->setActiveLayerId(item->data(0, layerIdRole).toULongLong());
    updateButtons();
}

void LayerPanel::addLayer()
{
    if (!m_controller || (m_lockAction && m_lockAction->isChecked()))
        return;
    const LayerId id = m_controller->createLayer();
    if (id != 0)
        m_controller->setActiveLayerId(id);
    refresh();
}

void LayerPanel::renameSelected()
{
    const LayerId id = selectedLayerId();
    const LayerData *layer = m_controller ? m_controller->document().diagram().findLayer(id) : nullptr;
    if (!layer || (m_lockAction && m_lockAction->isChecked()))
        return;
    bool accepted = false;
    const QString name = QInputDialog::getText(this, tr("Rename Layer"), tr("Layer name:"),
        QLineEdit::Normal, layer->name, &accepted).trimmed();
    if (accepted && !name.isEmpty())
        m_controller->renameLayer(id, name);
}

void LayerPanel::deleteSelected()
{
    const LayerId id = selectedLayerId();
    if (!m_controller || id == 0 || id == kDefaultLayerId || (m_lockAction && m_lockAction->isChecked()))
        return;
    LayerDeletionMode mode = LayerDeletionMode::MoveToDefault;
    const int count = m_controller->document().diagram().layerElementCount(id);
    if (count > 0) {
        QMessageBox dialog(this);
        dialog.setWindowTitle(tr("Delete Layer"));
        dialog.setText(tr("What should happen to the %1 objects in this layer?").arg(count));
        QPushButton *move = dialog.addButton(tr("Move to Default Layer"), QMessageBox::AcceptRole);
        QPushButton *remove = dialog.addButton(tr("Remove from This View"), QMessageBox::DestructiveRole);
        dialog.addButton(QMessageBox::Cancel);
        dialog.setDefaultButton(move);
        dialog.exec();
        if (dialog.clickedButton() == remove)
            mode = LayerDeletionMode::RemoveProjections;
        else if (dialog.clickedButton() != move)
            return;
    }
    m_controller->deleteLayer(id, mode);
    refresh();
}

void LayerPanel::moveSelected(int delta)
{
    const LayerId id = selectedLayerId();
    const int index = m_controller ? m_controller->document().diagram().layerIndex(id) : -1;
    if (index >= 0)
        m_controller->moveLayer(id, index + delta);
}

void LayerPanel::itemChanged(QTreeWidgetItem *item, int column)
{
    if (m_refreshing || !m_controller || !item || column < 1 || column > 3)
        return;
    if (m_lockAction && m_lockAction->isChecked()) {
        refresh();
        return;
    }
    const LayerId id = item->data(0, layerIdRole).toULongLong();
    const LayerData *layer = m_controller->document().diagram().findLayer(id);
    if (!layer)
        return;
    bool visible = layer->visible;
    bool selectable = layer->selectable;
    bool locked = layer->locked;
    const bool checked = item->checkState(column) == Qt::Checked;
    if (column == 1)
        visible = checked;
    else if (column == 2)
        selectable = checked;
    else
        locked = checked;
    m_controller->setLayerState(id, visible, selectable, locked);
}
