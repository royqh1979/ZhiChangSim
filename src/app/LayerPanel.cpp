#include "LayerPanel.h"

#include "DocumentController.h"

#include <QAbstractItemModel>
#include <QAction>
#include <QHBoxLayout>
#include <QInputDialog>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QMessageBox>
#include <QPushButton>
#include <QToolButton>
#include <QVBoxLayout>

using namespace qds::core;

namespace {
constexpr int layerIdRole = Qt::UserRole;

QToolButton *makeIconButton(const QIcon &icon, const QString &toolTip, const QString &objectName, QWidget *parent)
{
    auto *button = new QToolButton(parent);
    button->setObjectName(objectName);
    button->setIcon(icon);
    button->setToolTip(toolTip);
    button->setAutoRaise(true);
    button->setIconSize(QSize(16, 16));
    button->setFixedSize(22, 22);
    return button;
}
}

LayerPanel::LayerPanel(DocumentController *controller, QWidget *parent, QAction *lockAction)
    : QWidget(parent)
    , m_controller(controller)
    , m_lockAction(lockAction)
    , m_list(new QListWidget(this))
    , m_addButton(makeIconButton(QIcon(QStringLiteral(":/icons/layer-add.svg")), tr("Add Layer"),
          QStringLiteral("addLayerButton"), this))
    , m_deleteButton(makeIconButton(QIcon(QStringLiteral(":/icons/delete.svg")), tr("Delete Layer"),
          QStringLiteral("deleteLayerButton"), this))
    , m_renameButton(makeIconButton(QIcon(QStringLiteral(":/icons/properties.svg")), tr("Rename Layer"),
          QStringLiteral("renameLayerButton"), this))
    , m_upButton(makeIconButton(QIcon(QStringLiteral(":/icons/layer-up.svg")), tr("Move Layer Up"),
          QStringLiteral("moveLayerUpButton"), this))
    , m_downButton(makeIconButton(QIcon(QStringLiteral(":/icons/layer-down.svg")), tr("Move Layer Down"),
          QStringLiteral("moveLayerDownButton"), this))
{
    Q_INIT_RESOURCE(icons);
    setObjectName(QStringLiteral("layerPanel"));
    m_list->setObjectName(QStringLiteral("layerList"));
    m_list->setFrameShape(QFrame::NoFrame);
    m_list->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    m_list->setSelectionMode(QAbstractItemView::SingleSelection);
    m_list->setDragDropMode(QAbstractItemView::InternalMove);
    m_list->setDefaultDropAction(Qt::MoveAction);
    m_list->setDropIndicatorShown(true);
    m_list->setSpacing(1);

    auto *layout = new QVBoxLayout(this);
    layout->setContentsMargins(5, 5, 5, 5);
    layout->setSpacing(5);
    layout->addWidget(m_list);
    auto *tools = new QHBoxLayout;
    tools->setContentsMargins(0, 0, 0, 0);
    tools->setSpacing(2);
    for (QToolButton *button : {m_addButton, m_deleteButton, m_renameButton, m_upButton, m_downButton})
        tools->addWidget(button);
    tools->addStretch();
    layout->addLayout(tools);

    connect(m_addButton, &QToolButton::clicked, this, &LayerPanel::addLayer);
    connect(m_deleteButton, &QToolButton::clicked, this, &LayerPanel::deleteSelected);
    connect(m_renameButton, &QToolButton::clicked, this, &LayerPanel::renameSelected);
    connect(m_upButton, &QToolButton::clicked, this, [this]() { moveSelected(-1); });
    connect(m_downButton, &QToolButton::clicked, this, [this]() { moveSelected(1); });
    connect(m_list, &QListWidget::currentItemChanged, this,
        [this](QListWidgetItem *current, QListWidgetItem *) {
            if (!m_refreshing && m_controller && current)
                m_controller->setActiveLayerId(current->data(layerIdRole).toULongLong());
            updateButtons();
        });
    connect(m_list, &QListWidget::itemDoubleClicked, this, [this](QListWidgetItem *) { renameSelected(); });
    connect(m_list->model(), &QAbstractItemModel::rowsMoved, this, &LayerPanel::layerRowsMoved);
    if (m_controller)
        connect(m_controller, &DocumentController::documentChanged, this, &LayerPanel::refresh);
    refresh();
}

LayerId LayerPanel::selectedLayerId() const
{
    const QListWidgetItem *item = m_list->currentItem();
    return item ? item->data(layerIdRole).toULongLong() : 0;
}

void LayerPanel::createRow(LayerId id, QListWidgetItem *item)
{
    auto *widget = new QWidget(m_list->viewport());
    auto *layout = new QHBoxLayout(widget);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->setSpacing(2);
    auto *name = new QLabel(widget);
    name->setObjectName(QStringLiteral("layerNameLabel"));
    name->setAttribute(Qt::WA_TransparentForMouseEvents);
    name->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Preferred);
    auto *visible = makeIconButton(QIcon(QStringLiteral(":/icons/layer-visible.svg")), tr("Toggle visibility"),
        QStringLiteral("layerVisibleButton"), widget);
    auto *selectable = makeIconButton(QIcon(QStringLiteral(":/icons/select.svg")), tr("Toggle selectability"),
        QStringLiteral("layerSelectableButton"), widget);
    auto *locked = makeIconButton(QIcon(QStringLiteral(":/icons/route-lock.svg")), tr("Toggle locking"),
        QStringLiteral("layerLockedButton"), widget);
    for (QToolButton *button : {visible, selectable, locked}) {
        button->setCheckable(true);
        layout->addWidget(button);
    }
    layout->addWidget(name, 1);
    connect(visible, &QToolButton::clicked, this, [this, id]() { stateClicked(id); });
    connect(selectable, &QToolButton::clicked, this, [this, id]() { stateClicked(id); });
    connect(locked, &QToolButton::clicked, this, [this, id]() { stateClicked(id); });
    m_entries.insert(id, {widget, name, visible, selectable, locked});
    item->setSizeHint(QSize(160, 24));
    m_list->setItemWidget(item, widget);
}

void LayerPanel::removeRowWidget(QListWidgetItem *item)
{
    QWidget *widget = m_list->itemWidget(item);
    m_list->removeItemWidget(item);
    delete widget;
}

void LayerPanel::updateRow(LayerId id, const LayerData &layer)
{
    const LayerRow row = m_entries.value(id);
    if (!row.widget)
        return;
    row.name->setText(layer.name);
    row.name->setToolTip(layer.name);
    row.visible->setChecked(layer.visible);
    row.visible->setIcon(QIcon(layer.visible ? QStringLiteral(":/icons/layer-visible.svg")
                                             : QStringLiteral(":/icons/layer-hidden.svg")));
    row.visible->setToolTip(layer.visible ? tr("Visible; click to hide") : tr("Hidden; click to show"));
    row.selectable->setChecked(layer.selectable);
    row.selectable->setIcon(QIcon(layer.selectable ? QStringLiteral(":/icons/select.svg")
                                                   : QStringLiteral(":/icons/layer-unselectable.svg")));
    row.selectable->setToolTip(layer.selectable ? tr("Selectable; click to disable selection")
                                                : tr("Selection disabled; click to enable"));
    row.locked->setChecked(layer.locked);
    row.locked->setIcon(QIcon(layer.locked ? QStringLiteral(":/icons/route-lock.svg")
                                           : QStringLiteral(":/icons/layer-unlocked.svg")));
    row.locked->setToolTip(layer.locked ? tr("Locked; click to unlock") : tr("Unlocked; click to lock"));
}

void LayerPanel::refresh()
{
    m_refreshing = true;
    const LayerId selected = m_controller ? m_controller->activeLayerId() : kDefaultLayerId;
    m_list->setUpdatesEnabled(false);
    for (auto it = m_entries.begin(); it != m_entries.end();) {
        if (m_controller && m_controller->document().diagram().findLayer(it.key())) {
            ++it;
            continue;
        }
        for (int row = 0; row < m_list->count(); ++row) {
            QListWidgetItem *item = m_list->item(row);
            if (item->data(layerIdRole).toULongLong() == it.key()) {
                removeRowWidget(item);
                delete m_list->takeItem(row);
                break;
            }
        }
        it = m_entries.erase(it);
    }
    if (m_controller) {
        const auto &layers = m_controller->document().diagram().layers();
        for (int index = 0; index < layers.size(); ++index) {
            const LayerData &layer = layers[index];
            QListWidgetItem *item = nullptr;
            for (int row = 0; row < m_list->count(); ++row) {
                if (m_list->item(row)->data(layerIdRole).toULongLong() == layer.id) {
                    item = m_list->item(row);
                    break;
                }
            }
            if (!item) {
                item = new QListWidgetItem(m_list);
                item->setData(layerIdRole, static_cast<qulonglong>(layer.id));
                item->setFlags(Qt::ItemIsEnabled | Qt::ItemIsSelectable | Qt::ItemIsDragEnabled | Qt::ItemIsDropEnabled);
                createRow(layer.id, item);
            }
            updateRow(layer.id, layer);
            const int current = m_list->row(item);
            if (current != index) {
                removeRowWidget(item);
                QListWidgetItem *moved = m_list->takeItem(current);
                m_list->insertItem(index, moved);
                createRow(layer.id, moved);
                updateRow(layer.id, layer);
            }
            if (layer.id == selected)
                m_list->setCurrentRow(index);
        }
    }
    m_list->setUpdatesEnabled(true);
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
    m_list->setDragEnabled(!locked);
}

void LayerPanel::stateClicked(LayerId id)
{
    if (!m_controller)
        return;
    if (m_lockAction && m_lockAction->isChecked()) {
        refresh();
        return;
    }
    m_controller->setActiveLayerId(id);
    const LayerData *layer = m_controller->document().diagram().findLayer(id);
    const LayerRow row = m_entries.value(id);
    if (!layer || !row.widget)
        return;
    m_controller->setLayerState(id, row.visible->isChecked(), row.selectable->isChecked(), row.locked->isChecked());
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

void LayerPanel::layerRowsMoved(const QModelIndex &, int, int, const QModelIndex &, int)
{
    if (m_refreshing || !m_controller || (m_lockAction && m_lockAction->isChecked()))
        return;
    QVector<LayerId> order;
    for (int row = 0; row < m_list->count(); ++row)
        order.push_back(m_list->item(row)->data(layerIdRole).toULongLong());
    m_controller->reorderLayers(order);
}
