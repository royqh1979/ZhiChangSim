#include "DiagramScene.h"
#include "DiagramPalette.h"

#include "AppSettings.h"
#include "ChartItem.h"
#include "ChartSettingsDialog.h"
#include "SliderGroupItem.h"
#include "SliderGroupSettingsDialog.h"
#include "DocumentController.h"
#include "ModelParameterChoice.h"
#include "ModelParameterControl.h"
#include "ModelParameterSlider.h"

#include <QActionGroup>
#include <QApplication>
#include <QCheckBox>
#include <QDoubleValidator>
#include <QGraphicsLineItem>
#include <QGraphicsPathItem>
#include <QGraphicsProxyWidget>
#include <QGraphicsSceneContextMenuEvent>
#include <QGraphicsSceneMouseEvent>
#include <QGraphicsView>
#include <QHBoxLayout>
#include <QIcon>
#include <QImage>
#include <QKeyEvent>
#include <QLineEdit>
#include <QMenu>
#include <QMessageBox>
#include <QPainter>
#include <QPushButton>
#include <QSignalBlocker>
#include <QStyleOptionGraphicsItem>
#include <QToolButton>
#include <QToolTip>
#include <QtMath>

#include <algorithm>
#include <optional>

using namespace qds::core;

namespace {

bool isRouteTool(DiagramScene::Tool tool)
{
    return tool == DiagramScene::Tool::AddFlow || tool == DiagramScene::Tool::Connect;
}

bool isCreationTool(DiagramScene::Tool tool)
{
    return tool == DiagramScene::Tool::AddStock || tool == DiagramScene::Tool::AddVariable
        || tool == DiagramScene::Tool::AddCloud || tool == DiagramScene::Tool::AddComment
        || tool == DiagramScene::Tool::AddLoop || tool == DiagramScene::Tool::AddChart
        || tool == DiagramScene::Tool::AddSliderGroup;
}

int creationRank(ElementKind kind)
{
    if (kind == ElementKind::Flow)
        return 1;
    if (kind == ElementKind::Connector)
        return 2;
    return 0;
}

SliderGroupDefinition::Data sliderGroupData(const Document &document, const QVector<EntityId> &selected)
{
    QVector<const ModelElement *> candidates;
    for (const ModelElement &element : document.model().elements()) {
        if (document.isModelParameter(element.id())
            && (selected.isEmpty() || selected.contains(element.id())))
            candidates.push_back(&element);
    }
    if (candidates.isEmpty()) {
        for (const ModelElement &element : document.model().elements()) {
            if (document.isModelParameter(element.id()))
                candidates.push_back(&element);
        }
    }
    std::sort(candidates.begin(), candidates.end(), [](const ModelElement *left, const ModelElement *right) {
        return QString::localeAwareCompare(left->displayName(), right->displayName()) < 0;
    });
    SliderGroupDefinition::Data data;
    for (const ModelElement *element : candidates)
        data.parameterIds.push_back(element->id());
    return data;
}

DiagramItem *nodeAt(QGraphicsScene &scene, const QPointF &position)
{
    const QList<QGraphicsItem *> candidates = scene.items(position);
    for (QGraphicsItem *candidate : candidates) {
        auto *item = dynamic_cast<DiagramItem *>(candidate);
        if (item && !dynamic_cast<RoutedItem *>(item))
            return item;
    }
    return nullptr;
}

DiagramItem *connectionEndpointAt(QGraphicsScene &scene, const QPointF &position, bool connector)
{
    const QList<QGraphicsItem *> candidates = scene.items(position);
    for (QGraphicsItem *candidate : candidates) {
        auto *item = dynamic_cast<DiagramItem *>(candidate);
        if (!item || dynamic_cast<ArrowItem *>(item))
            continue;
        if (!connector || dynamic_cast<VariableItem *>(item) || dynamic_cast<FlowItem *>(item))
            return item;
    }
    return nullptr;
}

bool isFlowEndpoint(const DiagramItem *item)
{
    if (const auto *variable = dynamic_cast<const VariableItem *>(item))
        return variable->elementKind() == ElementKind::Stock;
    if (const auto *view = dynamic_cast<const ViewObjectItem *>(item))
        return view->kind() == ElementKind::Cloud;
    return false;
}

bool isSelectableItem(const DiagramItem *item)
{
    return item && item->isVisible() && (item->flags() & QGraphicsItem::ItemIsSelectable);
}

double stackingZ(const QGraphicsItem *item)
{
    double result = 0.0;
    for (const QGraphicsItem *current = item; current; current = current->parentItem())
        result += current->zValue();
    return result;
}

QString documentElementName(const DocumentElement &element)
{
    if (const auto *model = dynamic_cast<const ModelElement *>(&element))
        return (model->displayName());
    if (const auto *comment = dynamic_cast<const Comment *>(&element))
        return (comment->content());
    if (const auto *loop = dynamic_cast<const LoopIdentifier *>(&element))
        return loop->name();
    return {};
}

void makeControlPointsManual(Route &route)
{
    route.manual = true;
    for (RoutePoint &point : route.controlPoints)
        point.automatic = false;
}

} // namespace

DiagramScene::DiagramScene(DocumentController *controller, QObject *parent)
    : QGraphicsScene(parent)
    , m_controller(controller)
{
    Q_INIT_RESOURCE(icons);
    setSceneRect(-3000.0, -3000.0, 6000.0, 6000.0);
    connect(m_controller, &DocumentController::documentChanged, this, &DiagramScene::applyChangeNotification);
    connect(this, &QGraphicsScene::selectionChanged, this, &DiagramScene::syncControlPoints);
    connect(this, &QGraphicsScene::selectionChanged, this, &DiagramScene::syncChartResizeHandles);
    connect(this, &QGraphicsScene::selectionChanged, this, &DiagramScene::syncParameterEditor);
    ChangeNotification reset;
    reset.documentReset = true;
    applyChangeNotification(reset);
}

DiagramScene::~DiagramScene()
{
    blockSignals(true);
    finishInlineEdit(false);
    clearCreationPreview();
    m_controlHandles.clear();
    m_parameterEditor.clear();
    m_parameterControl.clear();
    m_items.clear();
    m_sceneLayers.clear();
    m_assistLayer = nullptr;
    m_rubberLine = nullptr;
    m_endpointPreviewItem.clear();
    m_endpointTarget.clear();
}

void DiagramScene::setTool(Tool tool)
{
    if (m_editingLocked && tool != Tool::Select)
        return;
    finishInlineEdit(false);
    clearCreationPreview();
    m_tool = tool;
    m_connectionSource = 0;
    cancelRubberLine();
    cancelEndpointPreview();
    createCreationPreview();
}

void DiagramScene::createCreationPreview()
{
    DiagramItem *preview = nullptr;
    if (m_tool == Tool::AddStock) {
        const Stock object(0);
        preview = new VariableItem(object, QPointF(), QStringLiteral("Stock"));
    } else if (m_tool == Tool::AddVariable) {
        const Variable object(0, ElementKind::Variable);
        preview = new VariableItem(object, QPointF(), QStringLiteral("Variable"));
    } else if (m_tool == Tool::AddCloud) {
        const Cloud object(0);
        preview = new ViewObjectItem(object, QPointF());
    } else if (m_tool == Tool::AddComment) {
        const Comment object(0);
        preview = new ViewObjectItem(object, QPointF());
    } else if (m_tool == Tool::AddLoop) {
        const LoopIdentifier object(0, m_loopCreationKind);
        preview = new ViewObjectItem(object, QPointF());
    } else if (m_tool == Tool::AddChart && m_controller) {
        const ChartDefinition object(0, ChartDefinition::Data {});
        preview = new ChartItem(object, m_controller->document(), QPointF());
    } else if (m_tool == Tool::AddSliderGroup && m_controller) {
        const SliderGroupDefinition object(0, SliderGroupDefinition::Data {});
        preview = new SliderGroupItem(object, m_controller, QPointF());
    }
    if (!preview)
        return;
    preview->setFlags(QGraphicsItem::GraphicsItemFlags());
    preview->setAcceptedMouseButtons(Qt::NoButton);
    preview->setOpacity(0.45);
    preview->setZValue(30.0);
    preview->setObjectName(QStringLiteral("creationPreview"));
    addItem(preview);
    preview->hide();
    m_creationPreview = preview;
}

void DiagramScene::updateCreationPreview(const QPointF &position)
{
    if (!m_creationPreview)
        createCreationPreview();
    if (!m_creationPreview)
        return;
    m_creationPreview->setPos(snapPoint(position));
    m_creationPreview->show();
}

void DiagramScene::hideCreationPreview()
{
    if (m_creationPreview)
        m_creationPreview->hide();
}

void DiagramScene::clearCreationPreview()
{
    if (!m_creationPreview)
        return;
    DiagramItem *preview = m_creationPreview.data();
    m_creationPreview.clear();
    removeItem(preview);
    delete preview;
}

qds::core::EntityId DiagramScene::createElementAt(ElementKind kind, const QPointF &position)
{
    if (!m_controller || m_editingLocked)
        return 0;
    if (!m_controller->canCreateInActiveLayer()) {
        emit operationRejected(tr("Select a visible, unlocked layer before creating elements."));
        return 0;
    }
    const QPointF snapped = snapPoint(position);
    clearCreationPreview();
    EntityId id = 0;
    if (kind == ElementKind::Chart) {
        id = m_controller->createChart(ChartDefinition::Data {}, snapped);
    } else if (kind == ElementKind::SliderGroup) {
        id = m_controller->createSliderGroup(sliderGroupData(m_controller->document(), selectedElementIds()), snapped);
    } else if (kind == ElementKind::Cloud)
        id = m_controller->createCloud(snapped);
    else if (kind == ElementKind::Comment)
        id = m_controller->createComment(tr("Comment"), snapped);
    else if (kind == ElementKind::LoopIdentifier)
        id = m_controller->createLoopIdentifier(m_loopCreationKind, LoopDirection::Clockwise, {}, snapped);
    else
        id = m_controller->createVariable(kind, snapped);
    clearSelection();
    if (DiagramItem *created = m_items.value(id))
        created->setSelected(true);
    emit editingFinished();
    return id;
}

DiagramScene::Tool DiagramScene::tool() const
{
    return m_tool;
}

void DiagramScene::setLoopCreationKind(LoopKind kind)
{
    if (m_loopCreationKind == kind)
        return;
    m_loopCreationKind = kind;
    if (m_tool == Tool::AddLoop) {
        clearCreationPreview();
        createCreationPreview();
    }
}

void DiagramScene::setEditingLocked(bool locked)
{
    if (m_editingLocked == locked)
        return;
    m_editingLocked = locked;
    finishInlineEdit(false);
    cancelRubberLine();
    cancelEndpointPreview();
    if (locked)
        setTool(Tool::Select);
    for (ControlPointHandle *handle : m_controlHandles)
        handle->setEnabled(!locked);
    refreshVisibility();
    syncChartResizeHandles();
    syncControlPoints();
    syncParameterEditor();
    emit editingFinished();
}

void DiagramScene::syncParameterEditor()
{
    auto *item = dynamic_cast<DiagramItem *>(selectedItems().value(0));
    const ModelElement *element = item && m_controller
        ? dynamic_cast<const ModelElement *>(m_controller->document().find(item->id())) : nullptr;
    const auto *lookup = dynamic_cast<const Lookup *>(element);
    const bool choiceControl = lookup && lookup->isModelParameter();
    const bool show = m_editingLocked && !m_simulationValuesActive && element
        && m_controller->document().isModelParameter(item->id())
        && (choiceControl || m_controller->document().scalarLiteralTargetValue(item->id()))
        && m_controller->canEditFromCanvas(item->id());
    if (!show) {
        if (m_parameterEditor)
            m_parameterEditor->hide();
        return;
    }
    const bool matchingControl = m_parameterControl
        && (choiceControl ? qobject_cast<ModelParameterChoice *>(m_parameterControl) != nullptr
                          : qobject_cast<ModelParameterSlider *>(m_parameterControl) != nullptr);
    if (m_parameterEditor && !matchingControl) {
        delete m_parameterEditor;
        m_parameterControl.clear();
    }
    if (!m_parameterEditor) {
        m_parameterControl = choiceControl
            ? static_cast<ModelParameterControl *>(new ModelParameterChoice(m_controller))
            : static_cast<ModelParameterControl *>(new ModelParameterSlider(m_controller));
        m_parameterEditor = new QGraphicsProxyWidget;
        m_parameterEditor->setWidget(m_parameterControl);
        m_parameterEditor->setZValue(25.0);
        addItem(m_parameterEditor);
    }
    m_parameterControl->selectParameter(item->id());
    QRectF anchor = item->shape().boundingRect();
    if (auto *flow = dynamic_cast<FlowItem *>(item))
        anchor = flow->labelRect().united(flow->valueRect());
    const QPointF bottom = item->mapToScene(QPointF(anchor.center().x(), anchor.bottom()));
    m_parameterEditor->setPos(bottom + QPointF(-m_parameterEditor->size().width() / 2.0, 4.0));
    m_parameterEditor->show();
}

void DiagramScene::removeSelected()
{
    if (!m_controller || m_editingLocked)
        return;
    const QVector<EntityId> ids = selectedElementIds();
    if (ids.isEmpty())
        return;
    bool hasModelSelection = false;
    for (const EntityId id : ids) {
        if (dynamic_cast<const ModelElement *>(m_controller->document().find(id))) {
            hasModelSelection = true;
            break;
        }
    }
    CanvasDeleteAction action = hasModelSelection ? loadCanvasDeleteAction() : CanvasDeleteAction::RemoveFromView;
    if (action == CanvasDeleteAction::Ask) {
        QMessageBox dialog;
        dialog.setObjectName(QStringLiteral("canvasDeleteDialog"));
        dialog.setWindowTitle(tr("Delete selection"));
        dialog.setText(tr("Remove the selection from this view or delete it from the model?"));
        dialog.setInformativeText(tr("Deleting from the model removes the elements from every view."));
        QPushButton *remove = dialog.addButton(tr("Remove from View"), QMessageBox::AcceptRole);
        QPushButton *removeFromModel = dialog.addButton(tr("Delete from Model"), QMessageBox::DestructiveRole);
        dialog.addButton(QMessageBox::Cancel);
        dialog.setDefaultButton(remove);
        dialog.setEscapeButton(QMessageBox::Cancel);
        auto *remember = new QCheckBox(tr("Remember this choice and do not ask again"), &dialog);
        remember->setObjectName(QStringLiteral("rememberDeleteChoice"));
        dialog.setCheckBox(remember);
        dialog.exec();
        if (dialog.clickedButton() == removeFromModel)
            action = CanvasDeleteAction::DeleteFromModel;
        else if (dialog.clickedButton() == remove)
            action = CanvasDeleteAction::RemoveFromView;
        else
            return;
        if (remember->isChecked())
            saveCanvasDeleteAction(action);
    }
    if (action == CanvasDeleteAction::DeleteFromModel) {
        m_controller->removeElements(ids);
        return;
    }
    for (EntityId id : ids) {
        if (!m_controller->canEditFromCanvas(id))
            return;
    }
    m_controller->removeProjections(ids);
}

bool DiagramScene::renameSelected(const QString &newName)
{
    DiagramItem *item = dynamic_cast<DiagramItem *>(selectedItems().value(0));
    if (!m_controller || m_editingLocked || !item || !m_controller->canEditFromCanvas(item->id()))
        return false;
    if (m_controller->renameElement(item->id(), newName))
        return true;
    if (!m_controller->canAssociateNewElement(item->id(), newName))
        return false;
    const auto answer = QMessageBox::question(nullptr, tr("Use existing model element"),
        tr("A model element named '%1' already exists but is not shown in this view.\n\nUse the existing model element?").arg(newName),
        QMessageBox::Yes | QMessageBox::Cancel, QMessageBox::Yes);
    return answer == QMessageBox::Yes && m_controller->associateNewElement(item->id(), newName);
}

bool DiagramScene::setSelectedEquation(const QString &equation)
{
    DiagramItem *item = dynamic_cast<DiagramItem *>(selectedItems().value(0));
    if (!m_controller || m_editingLocked || !item || !m_controller->canEditFromCanvas(item->id()))
        return false;
    const DocumentElement *element = m_controller->document().find(item->id());
    if (element && element->kind() == ElementKind::Stock)
        m_controller->setInitialEquation(item->id(), equation);
    else
        m_controller->setEquation(item->id(), equation);
    return true;
}

const ModelElement *DiagramScene::selectedModelElement() const
{
    DiagramItem *item = dynamic_cast<DiagramItem *>(selectedItems().value(0));
    return m_controller && item ? dynamic_cast<const ModelElement *>(m_controller->document().find(item->id())) : nullptr;
}

const Comment *DiagramScene::selectedComment() const
{
    DiagramItem *item = dynamic_cast<DiagramItem *>(selectedItems().value(0));
    return m_controller && item ? dynamic_cast<const Comment *>(m_controller->document().find(item->id())) : nullptr;
}

QVector<EntityId> DiagramScene::selectedElementIds() const
{
    QVector<EntityId> ids;
    for (QGraphicsItem *graphicsItem : selectedItems()) {
        if (auto *item = dynamic_cast<DiagramItem *>(graphicsItem))
            ids.push_back(item->id());
    }
    return ids;
}

QVector<EntityId> DiagramScene::findElements(const QString &text) const
{
    QVector<EntityId> matches;
    if (!m_controller)
        return matches;
    for (const DocumentElement *element : m_controller->document().view(m_controller->activeViewId()).projectedElements()) {
        if (documentElementName(*element).contains(text, Qt::CaseInsensitive))
            matches.push_back(element->id());
    }
    return matches;
}

void DiagramScene::selectAllItems()
{
    const QList<QGraphicsItem *> allItems = items();
    for (QGraphicsItem *item : allItems) {
        if ((item->flags() & QGraphicsItem::ItemIsSelectable) && item->isVisible())
            item->setSelected(true);
    }
}

void DiagramScene::alignSelected(Qt::Alignment alignment)
{
    if (!m_controller || m_editingLocked)
        return;
    QVector<DiagramItem *> selected;
    for (QGraphicsItem *item : selectedItems()) {
        auto *diagramItem = dynamic_cast<DiagramItem *>(item);
        if (diagramItem && (diagramItem->flags() & QGraphicsItem::ItemIsMovable))
            selected.append(diagramItem);
    }
    if (selected.size() < 2)
        return;

    QVector<std::pair<EntityId, QPointF>> positions;
    for (DiagramItem *item : selected) {
        QPointF position = item->pos();
        if (alignment & Qt::AlignLeft)
            position.setX(std::min(position.x(), selected.front()->pos().x()));
        for (DiagramItem *other : selected) {
            if (alignment & Qt::AlignLeft)
                position.setX(std::min(position.x(), other->pos().x()));
            else if (alignment & Qt::AlignRight)
                position.setX(std::max(position.x(), other->pos().x()));
            else if (alignment & Qt::AlignTop)
                position.setY(std::min(position.y(), other->pos().y()));
            else if (alignment & Qt::AlignBottom)
                position.setY(std::max(position.y(), other->pos().y()));
        }
        if (alignment & Qt::AlignHCenter) {
            double center = 0.0;
            for (DiagramItem *other : selected)
                center += other->pos().x();
            position.setX(center / selected.size());
        } else if (alignment & Qt::AlignVCenter) {
            double center = 0.0;
            for (DiagramItem *other : selected)
                center += other->pos().y();
            position.setY(center / selected.size());
        }
        positions.push_back({item->id(), position});
    }
    m_controller->moveElements(positions);
}

void DiagramScene::distributeSelected(bool horizontal)
{
    if (!m_controller || m_editingLocked)
        return;
    QVector<DiagramItem *> selected;
    for (QGraphicsItem *item : selectedItems()) {
        auto *diagramItem = dynamic_cast<DiagramItem *>(item);
        if (diagramItem && (diagramItem->flags() & QGraphicsItem::ItemIsMovable))
            selected.append(diagramItem);
    }
    if (selected.size() < 3)
        return;
    std::sort(selected.begin(), selected.end(), [horizontal](DiagramItem *left, DiagramItem *right) {
        return horizontal ? left->pos().x() < right->pos().x() : left->pos().y() < right->pos().y();
    });
    const double start = horizontal ? selected.front()->pos().x() : selected.front()->pos().y();
    const double end = horizontal ? selected.back()->pos().x() : selected.back()->pos().y();
    const double spacing = (end - start) / (selected.size() - 1);
    QVector<std::pair<EntityId, QPointF>> positions;
    for (int index = 1; index < selected.size() - 1; ++index) {
        QPointF position = selected[index]->pos();
        if (horizontal)
            position.setX(start + spacing * index);
        else
            position.setY(start + spacing * index);
        positions.push_back({selected[index]->id(), position});
    }
    m_controller->moveElements(positions);
}

void DiagramScene::setGridVisible(bool visible)
{
    m_gridVisible = visible;
    update();
}

QRectF DiagramScene::documentItemsBoundingRect() const
{
    QRectF bounds;
    for (const DiagramItem *item : m_items)
        bounds = bounds.united(item->sceneBoundingRect());
    return bounds;
}

QRectF DiagramScene::contentRect(bool selectionOnly) const
{
    if (selectionOnly) {
        QRectF bounds;
        const QList<QGraphicsItem *> selection = selectedItems();
        for (const QGraphicsItem *item : selection) {
            if (dynamic_cast<const DiagramItem *>(item))
                bounds = bounds.united(item->sceneBoundingRect());
        }
        return bounds.isEmpty() ? QRectF() : bounds.adjusted(-20.0, -20.0, 20.0, 20.0);
    }
    const QRectF bounds = documentItemsBoundingRect();
    return bounds.isEmpty() ? QRectF(0.0, 0.0, 400.0, 300.0) : bounds.adjusted(-20.0, -20.0, 20.0, 20.0);
}

QImage DiagramScene::renderImage(bool selectionOnly)
{
    const QRectF bounds = contentRect(selectionOnly);
    if (bounds.isEmpty())
        return {};
    const double scale = std::max(0.01, std::min({2.0, 16384.0 / bounds.width(), 16384.0 / bounds.height()}));
    QImage image(qMax(1, qCeil(bounds.width() * scale)), qMax(1, qCeil(bounds.height() * scale)), QImage::Format_RGB32);
    image.fill(diagram_palette::CanvasBackgroundColor);

    const QList<QGraphicsItem *> selection = selectedItems();
    const bool gridVisible = m_gridVisible;
    const bool rubberVisible = m_rubberLine && m_rubberLine->isVisible();
    const bool creationPreviewVisible = m_creationPreview && m_creationPreview->isVisible();
    const bool editorVisible = m_inlineEditor && m_inlineEditor->isVisible();
    const bool literalEditorVisible = m_parameterEditor && m_parameterEditor->isVisible();
    QWidget *editorWidget = m_inlineEditor ? m_inlineEditor->widget() : nullptr;
    const bool editorSignalsBlocked = editorWidget && editorWidget->blockSignals(true);
    if (m_rubberLine)
        m_rubberLine->hide();
    if (m_creationPreview)
        m_creationPreview->hide();
    if (m_inlineEditor)
        m_inlineEditor->hide();
    if (m_parameterEditor)
        m_parameterEditor->hide();
    for (QGraphicsItem *item : m_linkHighlights)
        item->hide();
    clearSelection();
    setGridVisible(false);
    {
        QPainter painter(&image);
        painter.setRenderHint(QPainter::Antialiasing);
        painter.setRenderHint(QPainter::TextAntialiasing);
        if (selectionOnly) {
            painter.setWorldTransform(QTransform::fromScale(image.width() / bounds.width(), image.height() / bounds.height()), true);
            painter.translate(-bounds.topLeft());
            QList<QGraphicsItem *> ordered = selection;
            std::sort(ordered.begin(), ordered.end(), [](const QGraphicsItem *left, const QGraphicsItem *right) {
                return stackingZ(left) < stackingZ(right);
            });
            for (QGraphicsItem *item : ordered) {
                painter.save();
                painter.setWorldTransform(item->sceneTransform(), true);
                QStyleOptionGraphicsItem option;
                option.exposedRect = item->boundingRect();
                option.levelOfDetail = QStyleOptionGraphicsItem::levelOfDetailFromTransform(painter.worldTransform());
                item->paint(&painter, &option, nullptr);
                painter.restore();
            }
        } else {
            render(&painter, QRectF(QPointF(0.0, 0.0), QSizeF(image.size())), bounds, Qt::IgnoreAspectRatio);
        }
    }
    setGridVisible(gridVisible);
    for (QGraphicsItem *item : selection)
        item->setSelected(true);
    if (m_rubberLine)
        m_rubberLine->setVisible(rubberVisible);
    if (m_creationPreview)
        m_creationPreview->setVisible(creationPreviewVisible);
    if (m_inlineEditor)
        m_inlineEditor->setVisible(editorVisible);
    if (m_parameterEditor)
        m_parameterEditor->setVisible(literalEditorVisible);
    for (QGraphicsItem *item : m_linkHighlights)
        item->show();
    if (editorWidget)
        editorWidget->blockSignals(editorSignalsBlocked);
    return image;
}

void DiagramScene::refreshAppearance()
{
    if (!m_controller)
        return;
    for (DiagramItem *item : m_items) {
        const EntityId id = item->id();
        item->setFontStyle(m_controller->document().view(m_controller->activeViewId()).fontStyle(id));
        if (!dynamic_cast<RoutedItem *>(item))
            m_obstacles.upsert(id, item->sceneBoundingRect().adjusted(-12.0, -12.0, 12.0, 12.0));
        updateDependentRoutes(id);
    }
    syncControlPoints();
    updateSceneRect();
    syncParameterEditor();
}

void DiagramScene::setSnapEnabled(bool enabled)
{
    m_snapEnabled = enabled;
}

QPointF DiagramScene::snapPoint(const QPointF &position) const
{
    if (!m_snapEnabled)
        return position;
    return QPointF(qRound64(position.x() / m_gridSize) * m_gridSize, qRound64(position.y() / m_gridSize) * m_gridSize);
}

void DiagramScene::setSelectedRouteMode(RouteMode mode)
{
    if (!m_controller || m_editingLocked)
        return;
    for (QGraphicsItem *item : selectedItems()) {
        auto *routed = dynamic_cast<RoutedItem *>(item);
        if (!routed || !m_controller->canEditFromCanvas(routed->id())
            || (routed->type() == FlowItem::Type && mode == RouteMode::Orthogonal))
            continue;
        Route route = m_controller->document().view(m_controller->activeViewId()).route(routed->id());
        route.mode = mode;
        route.manual = true;
        if (mode == RouteMode::Straight)
            route.controlPoints.clear();
        else if (mode == RouteMode::Bezier) {
            if (route.controlPoints.size() != 1)
                route.controlPoints = defaultConnectorRoute().controlPoints;
            makeControlPointsManual(route);
        }
        m_controller->setRoute(routed->id(), route);
    }
}

void DiagramScene::resetSelectedRoute()
{
    if (!m_controller || m_editingLocked)
        return;
    for (QGraphicsItem *item : selectedItems()) {
        if (auto *routed = dynamic_cast<RoutedItem *>(item)) {
            if (!m_controller->canEditFromCanvas(routed->id()))
                continue;
            Route route;
            if (routed->type() == FlowItem::Type) {
                route.mode = RouteMode::Straight;
            } else {
                route = defaultConnectorRoute();
            }
            m_controller->setRoute(routed->id(), route);
        }
    }
}

DiagramItem *DiagramScene::item(EntityId id) const
{
    return m_items.value(id);
}

DiagramItem *DiagramScene::realLinkItem(const LoopLink &link) const
{
    if (!m_controller)
        return nullptr;
    if (const DocumentElement *source = m_controller->document().find(link.source); source && source->kind() == ElementKind::Flow)
        return m_items.value(link.source);
    for (const ViewElement *element : m_controller->document().view(m_controller->activeViewId()).elements()) {
        if (element->kind() != ElementKind::Connector)
            continue;
        const Connector &connector = static_cast<const Connector &>(*element);
        if (connector.from() == link.source && connector.to() == link.target)
            return m_items.value(connector.id());
    }
    return nullptr;
}

void DiagramScene::addLinkHighlight(const QPainterPath &path, bool projected)
{
    auto *item = new QGraphicsPathItem(path);
    item->setData(0, QStringLiteral("loopAnalysisHighlight"));
    item->setPen(QPen(diagram_palette::LoopAnalysisHighlightColor, 2.0, projected ? Qt::DashLine : Qt::SolidLine));
    item->setZValue(40.0);
    item->setFlag(QGraphicsItem::ItemIsSelectable, false);
    item->setAcceptedMouseButtons(Qt::NoButton);
    addItem(item);
    if (m_assistLayer)
        m_assistLayer->addChild(item);
    m_linkHighlights.push_back(item);
}

QString DiagramScene::highlightCausalLinks(const QVector<LoopLink> &links)
{
    clearLinkHighlights();
    int projected = 0;
    QSet<EntityId> nodes;
    for (const LoopLink &link : links) {
        nodes.insert(link.source);
        nodes.insert(link.target);
    }
    for (EntityId id : nodes) {
        DiagramItem *item = m_items.value(id);
        if (!item) {
            ++projected;
            continue;
        }
        addLinkHighlight(item->sceneShape(), !item->isVisible());
        projected += item->isVisible() ? 0 : 1;
    }
    for (const LoopLink &link : links) {
        if (DiagramItem *item = realLinkItem(link)) {
            if (auto *routed = dynamic_cast<RoutedItem *>(item)) {
                addLinkHighlight(routed->geometryPath(), !item->isVisible());
                projected += item->isVisible() ? 0 : 1;
            } else {
                ++projected;
            }
            continue;
        }
        DiagramItem *source = m_items.value(link.source);
        DiagramItem *target = m_items.value(link.target);
        if (!source || !target) {
            ++projected;
            continue;
        }
        const QPointF begin = source->boundaryPointToward(target->center());
        const QPointF end = target->boundaryPointToward(source->center());
        QPainterPath path;
        path.moveTo(begin);
        path.lineTo(end);
        const QLineF line(begin, end);
        if (line.length() > 0.0) {
            const QPointF direction(line.dx() / line.length(), line.dy() / line.length());
            const QPointF normal(-direction.y(), direction.x());
            QPolygonF head;
            head << end << end - direction * 10.0 + normal * 4.0 << end - direction * 10.0 - normal * 4.0;
            path.addPolygon(head);
            path.closeSubpath();
        }
        addLinkHighlight(path, true);
        ++projected;
    }
    return tr("Highlighting %1 items (%2 hidden or missing projections).").arg(m_linkHighlights.size()).arg(projected);
}

void DiagramScene::clearLinkHighlights()
{
    qDeleteAll(m_linkHighlights);
    m_linkHighlights.clear();
}

bool DiagramScene::selectLoop(const ModelLoop &loop, QString *message)
{
    QSet<EntityId> required;
    QSet<EntityId> selected;
    for (EntityId id : loop.path)
        required.insert(id);
    for (const LoopLink &link : loop.links) {
        if (DiagramItem *item = realLinkItem(link))
            required.insert(item->id());
    }
    for (EntityId id : required) {
        DiagramItem *item = m_items.value(id);
        if (item && item->isVisible() && (item->flags() & QGraphicsItem::ItemIsSelectable))
            selected.insert(id);
    }
    if (selected.isEmpty()) {
        if (message)
            *message = tr("No visible loop elements to select.");
        return false;
    }
    clearSelection();
    for (EntityId id : selected)
        m_items.value(id)->setSelected(true);
    if (message) {
        *message = tr("Selected %1 items (%2 hidden or unavailable).")
            .arg(selected.size()).arg(required.size() - selected.size());
    }
    return true;
}

bool DiagramScene::canSelectLoopLink(const LoopLink &link) const
{
    const DiagramItem *connection = realLinkItem(link);
    const DiagramItem *source = m_items.value(link.source);
    const DiagramItem *target = m_items.value(link.target);
    return isSelectableItem(connection) && isSelectableItem(source) && isSelectableItem(target);
}

bool DiagramScene::selectLoopLink(const LoopLink &link, QString *message)
{
    if (!canSelectLoopLink(link)) {
        if (message)
            *message = tr("The link or one of its endpoints is missing or hidden.");
        return false;
    }
    clearSelection();
    realLinkItem(link)->setSelected(true);
    m_items.value(link.source)->setSelected(true);
    m_items.value(link.target)->setSelected(true);
    if (message)
        *message = tr("Selected the link and both endpoint variables.");
    return true;
}

void DiagramScene::keyPressEvent(QKeyEvent *event)
{
    if (event->key() == Qt::Key_Escape) {
        if (isCreationTool(m_tool) || isRouteTool(m_tool)) {
            if (isRouteTool(m_tool))
                m_connectionSource = 0;
            setTool(Tool::Select);
            emit editingFinished();
            event->accept();
            return;
        }
    }
    if (event->key() == Qt::Key_Space)
        m_spacePressed = true;
    QGraphicsScene::keyPressEvent(event);
}

void DiagramScene::keyReleaseEvent(QKeyEvent *event)
{
    if (event->key() == Qt::Key_Space)
        m_spacePressed = false;
    QGraphicsScene::keyReleaseEvent(event);
}

DiagramScene::DirectEditTarget DiagramScene::directEditTargetAt(const QPointF &scenePos) const
{
    if (!m_controller || m_tool != Tool::Select)
        return {};
    DiagramItem *item = nullptr;
    const QList<QGraphicsItem *> candidates = items(scenePos, Qt::IntersectsItemBoundingRect);
    for (QGraphicsItem *candidate : candidates) {
        auto *flow = dynamic_cast<FlowItem *>(candidate);
        if (flow && flow->labelRect().contains(flow->mapFromScene(scenePos))) {
            item = flow;
            break;
        }
    }
    if (!item)
        item = dynamic_cast<DiagramItem *>(itemAt(scenePos, QTransform()));
    if (!item || !item->isSelected() || selectedItems().size() != 1)
        return {};

    const DocumentElement *element = m_controller->document().find(item->id());
    const bool nameEditable = dynamic_cast<const ModelElement *>(element) || dynamic_cast<const Comment *>(element);
    if (!m_editingLocked && nameEditable && m_controller->canEditFromCanvas(item->id())
        && item->labelRect().contains(item->mapFromScene(scenePos))) {
        return {item, DirectEditKind::Name};
    }

    if (m_simulationValuesActive) {
        QRectF rect;
        if (auto *variable = dynamic_cast<VariableItem *>(item))
            rect = variable->valueRect();
        else if (auto *flow = dynamic_cast<FlowItem *>(item))
            rect = flow->valueRect();
        if (!rect.isEmpty() && rect.contains(item->mapFromScene(scenePos)))
            return {item, DirectEditKind::Value};
    }
    return {};
}

bool DiagramScene::isDirectEditTextAt(const QPointF &scenePos) const
{
    return directEditTargetAt(scenePos).kind != DirectEditKind::None;
}

void DiagramScene::mousePressEvent(QGraphicsSceneMouseEvent *event)
{
    m_pressTimer.invalidate();
    m_pressEditId = 0;
    m_pressEditKind = DirectEditKind::None;
    if (event->button() == Qt::LeftButton && m_tool == Tool::Select) {
        m_pressScreenPos = event->screenPos();
        m_pressTimer.start();
        const DirectEditTarget target = directEditTargetAt(event->scenePos());
        if (target.item) {
            m_pressEditId = target.item->id();
            m_pressEditKind = target.kind;
        }
    }
    if (event->button() == Qt::RightButton && (isCreationTool(m_tool) || isRouteTool(m_tool))) {
        setTool(Tool::Select);
        clearSelection();
        emit editingFinished();
        event->accept();
        return;
    }

    if (event->button() == Qt::LeftButton && m_tool != Tool::Select && !isRouteTool(m_tool)) {
        ElementKind kind = ElementKind::Stock;
        if (m_tool == Tool::AddVariable)
            kind = ElementKind::Variable;
        else if (m_tool == Tool::AddCloud)
            kind = ElementKind::Cloud;
        else if (m_tool == Tool::AddComment)
            kind = ElementKind::Comment;
        else if (m_tool == Tool::AddLoop)
            kind = ElementKind::LoopIdentifier;
        else if (m_tool == Tool::AddChart)
            kind = ElementKind::Chart;
        else if (m_tool == Tool::AddSliderGroup)
            kind = ElementKind::SliderGroup;
        createElementAt(kind, event->scenePos());
        event->accept();
        return;
    }

    if (event->button() == Qt::LeftButton && m_rubberLine) {
        finishConnection(event->scenePos());
        event->accept();
        return;
    }

    if (event->button() == Qt::LeftButton && isRouteTool(m_tool)) {
        DiagramItem *item = connectionEndpointAt(*this, event->scenePos(), m_tool == Tool::Connect);
        if (m_tool == Tool::AddFlow && item && !isFlowEndpoint(item)) {
            event->accept();
            return;
        }
        if (!item && m_tool != Tool::AddFlow) {
            event->accept();
            return;
        }
        m_connectionSource = item ? item->id() : 0;
        m_connectionStart = item ? item->center() : snapPoint(event->scenePos());
        clearSelection();
        if (item)
            item->setSelected(true);
        m_rubberLine = new QGraphicsLineItem(QLineF(m_connectionStart, event->scenePos()));
        m_rubberLine->setPen(QPen(diagram_palette::SelectionColor, 2.0, Qt::DashLine));
        m_rubberLine->setZValue(20.0);
        addItem(m_rubberLine);
        event->accept();
        return;
    }

    DiagramItem *pressedNode = event->button() == Qt::LeftButton && m_tool == Tool::Select
        ? nodeAt(*this, event->scenePos()) : nullptr;
    if (pressedNode) {
        QGraphicsScene::mousePressEvent(event);
        if (auto *canvas = qobject_cast<CanvasWidgetItem *>(pressedNode); canvas && canvas->isResizing())
            return;
        m_dragCursorItem = pressedNode;
        pressedNode->updateDragCursor(event->modifiers());
        m_variableDragging = true;
        m_dragStart = event->scenePos();
        m_dragOrigins.clear();
        bool pressedInSelection = false;
        for (QGraphicsItem *selected : selectedItems()) {
            auto *item = dynamic_cast<DiagramItem *>(selected);
            if (item && (item->flags() & QGraphicsItem::ItemIsMovable)) {
                m_dragOrigins.insert(item->id(), item->pos());
                pressedInSelection = pressedInSelection || item == pressedNode;
            }
        }
        if (!pressedInSelection && (pressedNode->flags() & QGraphicsItem::ItemIsMovable)) {
            m_dragOrigins.clear();
            m_dragOrigins.insert(pressedNode->id(), pressedNode->pos());
        }
        return;
    }
    const QGraphicsItem *pressedItem = event->button() == Qt::LeftButton && m_tool == Tool::Select
        ? itemAt(event->scenePos(), QTransform()) : nullptr;
    if (event->button() == Qt::LeftButton && m_tool == Tool::Select
        && (!pressedItem || dynamic_cast<const RoutedItem *>(pressedItem))) {
        m_areaSelecting = true;
        syncControlPoints();
    }
    QGraphicsScene::mousePressEvent(event);
}

void DiagramScene::mouseMoveEvent(QGraphicsSceneMouseEvent *event)
{
    if (m_dragCursorItem)
        m_dragCursorItem->updateDragCursor(event->modifiers());
    if (isCreationTool(m_tool)) {
        updateCreationPreview(event->scenePos());
        event->accept();
        return;
    }
    if (m_rubberLine) {
        DiagramItem *source = m_items.value(m_connectionSource);
        m_rubberLine->setLine(QLineF(source ? source->center() : m_connectionStart, event->scenePos()));
        DiagramItem *target = connectionEndpointAt(*this, event->scenePos(), m_tool == Tool::Connect);
        const bool validTarget = target && (m_tool != Tool::AddFlow || isFlowEndpoint(target));
        setEndpointTarget(validTarget && target->id() != m_connectionSource ? target : nullptr);
        event->accept();
        return;
    }
    if (m_variableDragging && (m_copyDragDriven || (event->modifiers() & Qt::ControlModifier))) {
        QPointF delta = event->scenePos() - m_dragStart;
        if (event->modifiers() & Qt::ShiftModifier) {
            if (std::abs(delta.x()) >= std::abs(delta.y()))
                delta.setY(0.0);
            else
                delta.setX(0.0);
        }
        if (event->modifiers() & Qt::ControlModifier) {
            if (m_copyGhosts.isEmpty()) {
                for (auto it = m_dragOrigins.constBegin(); it != m_dragOrigins.constEnd(); ++it) {
                    if (DiagramItem *item = m_items.value(it.key()))
                        item->setPos(it.value());
                }
                createCopyGhosts();
            }
            m_copyDragDriven = true;
            for (auto it = m_dragOrigins.constBegin(); it != m_dragOrigins.constEnd(); ++it) {
                if (DiagramItem *ghost = m_copyGhosts.value(it.key()))
                    ghost->setPos(it.value() + delta);
            }
        } else {
            clearCopyGhosts();
            for (auto it = m_dragOrigins.constBegin(); it != m_dragOrigins.constEnd(); ++it) {
                if (DiagramItem *item = m_items.value(it.key()))
                    item->setPos(it.value() + delta);
            }
        }
        event->accept();
        return;
    }
    QGraphicsScene::mouseMoveEvent(event);
    if (m_variableDragging && (event->modifiers() & Qt::ShiftModifier)) {
        QPointF delta = event->scenePos() - m_dragStart;
        if (std::abs(delta.x()) >= std::abs(delta.y()))
            delta.setY(0.0);
        else
            delta.setX(0.0);
        for (auto it = m_dragOrigins.constBegin(); it != m_dragOrigins.constEnd(); ++it) {
            if (DiagramItem *item = m_items.value(it.key()))
                item->setPos(it.value() + delta);
        }
    }
}

void DiagramScene::mouseReleaseEvent(QGraphicsSceneMouseEvent *event)
{
    const bool directClick = event->button() == Qt::LeftButton && m_tool == Tool::Select
        && m_pressEditKind != DirectEditKind::None && m_pressTimer.isValid()
        && !m_pressTimer.hasExpired(QApplication::startDragTime())
        && (event->screenPos() - m_pressScreenPos).manhattanLength() < QApplication::startDragDistance();
    QGraphicsScene::mouseReleaseEvent(event);
    if (m_dragCursorItem)
        m_dragCursorItem->restoreHoverCursor();
    m_dragCursorItem.clear();
    m_variableDragging = false;
    m_copyDragDriven = false;
    m_dragOrigins.clear();
    clearCopyGhosts();
    if (m_areaSelecting) {
        m_areaSelecting = false;
        syncControlPoints();
    }
    if (directClick) {
        const DirectEditTarget target = directEditTargetAt(event->scenePos());
        if (target.item && target.item->id() == m_pressEditId && target.kind == m_pressEditKind) {
            if (target.kind == DirectEditKind::Name)
                beginInlineEdit(target.item);
            else if (target.kind == DirectEditKind::Value)
                beginInteractiveValueEdit(target.item);
            event->accept();
        }
    }
    m_pressTimer.invalidate();
    m_pressEditId = 0;
    m_pressEditKind = DirectEditKind::None;
}

void DiagramScene::createCopyGhosts()
{
    if (!m_controller)
        return;
    for (auto it = m_dragOrigins.constBegin(); it != m_dragOrigins.constEnd(); ++it) {
        const DiagramItem *source = m_items.value(it.key());
        const DocumentElement *element = m_controller->document().find(it.key());
        if (!source || !element)
            continue;
        if (element->kind() == ElementKind::Chart || element->kind() == ElementKind::SliderGroup)
            continue;
        DiagramItem *ghost = nullptr;
        if (const auto *model = dynamic_cast<const ModelElement *>(element))
            ghost = new VariableItem(*model, it.value());
        else if (const auto *viewObject = dynamic_cast<const ViewElement *>(element))
            ghost = new ViewObjectItem(*viewObject, it.value());
        if (!ghost)
            continue;
        ghost->setEnabled(false);
        ghost->setOpacity(0.45);
        ghost->setZValue(24.0);
        ghost->setObjectName(QStringLiteral("copyDragPreview"));
        addItem(ghost);
        m_copyGhosts.insert(it.key(), ghost);
    }
}

void DiagramScene::clearCopyGhosts()
{
    for (auto it = m_copyGhosts.begin(); it != m_copyGhosts.end(); ++it) {
        if (it.value()) {
            removeItem(it.value());
            delete it.value();
        }
    }
    m_copyGhosts.clear();
}

bool DiagramScene::addSelectedToView(ViewId targetViewId)
{
    if (!m_controller || m_editingLocked)
        return false;
    const QVector<EntityId> ids = selectedElementIds();
    if (ids.isEmpty())
        return false;
    const ProjectionAdditionPlan plan = m_controller->addToViewPlan(targetViewId, ids);
    if (!plan.issues.isEmpty()) {
        emit operationRejected(plan.issues.front().message);
        return false;
    }
    if (plan.confirmationRequired) {
        const auto answer = QMessageBox::question(nullptr, tr("Add to View"),
            tr("The selection requires %1 additional Cloud endpoint(s). Add them to the target View?")
                .arg(plan.automaticClouds.size()),
            QMessageBox::Yes | QMessageBox::Cancel, QMessageBox::Yes);
        if (answer != QMessageBox::Yes)
            return false;
        const ProjectionAdditionPlan confirmed = m_controller->addToViewPlan(targetViewId, ids);
        if (!confirmed.issues.isEmpty() || confirmed.automaticClouds != plan.automaticClouds) {
            emit operationRejected(tr("The projection requirements changed while the confirmation was open."));
            return false;
        }
    }
    const bool added = m_controller->addElementsToView(targetViewId, ids, true);
    if (!added)
        emit operationRejected(tr("Could not add the selection. Check the target View's active Layer and endpoints."));
    return added;
}

void DiagramScene::deleteSelectedFromModel()
{
    if (!m_controller || m_editingLocked)
        return;
    const QVector<EntityId> ids = selectedElementIds();
    if (ids.isEmpty())
        return;
    const auto answer = QMessageBox::warning(nullptr, tr("Delete from model"),
        tr("Delete the selected model elements from the model and every view?"),
        QMessageBox::Yes | QMessageBox::Cancel, QMessageBox::Cancel);
    if (answer == QMessageBox::Yes)
        m_controller->removeElements(ids);
}

void DiagramScene::addEditingLockAction(QMenu &menu)
{
    QAction *action = menu.addAction(QIcon(QStringLiteral(":/icons/route-lock.svg")),
        m_editingLocked ? tr("Unlock model") : tr("Lock model"));
    action->setObjectName(QStringLiteral("lockContextAction"));
    action->setCheckable(true);
    action->setChecked(m_editingLocked);
    connect(action, &QAction::toggled, this, &DiagramScene::editingLockRequested);
}

void DiagramScene::contextMenuEvent(QGraphicsSceneContextMenuEvent *event)
{
    QGraphicsItem *directItem = itemAt(event->scenePos(), QTransform());
    auto *item = dynamic_cast<DiagramItem *>(directItem);
    for (QGraphicsItem *parent = directItem ? directItem->parentItem() : nullptr; !item && parent;
         parent = parent->parentItem())
        item = dynamic_cast<DiagramItem *>(parent);
    if (!m_controller || (item && isRouteTool(m_tool))) {
        QGraphicsScene::contextMenuEvent(event);
        return;
    }
    if (!item) {
        QMenu menu;
        addEditingLockAction(menu);
        menu.exec(event->screenPos());
        event->accept();
        return;
    }

    if (!item->isSelected()) {
        clearSelection();
        item->setSelected(true);
    }
    const EntityId id = item->id();
    const DocumentElement *element = m_controller->document().find(id);
    auto *routed = dynamic_cast<RoutedItem *>(item);
    QMenu menu;
    const auto *chart = dynamic_cast<const ChartDefinition *>(element);
    const auto *sliderGroup = dynamic_cast<const SliderGroupDefinition *>(element);
    if (!chart && !sliderGroup) {
        QAction *formula = menu.addAction(tr("Formula editor..."));
        formula->setObjectName(QStringLiteral("formulaEditorAction"));
        formula->setEnabled(dynamic_cast<const ModelElement *>(element) != nullptr && m_controller->canEditFromCanvas(id));
        connect(formula, &QAction::triggered, this, [this, id]() {
            emit formulaEditorRequested(id);
        });
    }
    QAction *display = menu.addAction(tr("Display properties..."));
    display->setObjectName(QStringLiteral("displayPropertiesAction"));
    display->setEnabled(!m_editingLocked && routed == nullptr && m_controller->canEditFromCanvas(id));
    connect(display, &QAction::triggered, this, [this, id]() {
        emit displayPropertiesRequested(id);
    });
    if (chart && selectedElementIds().size() == 1) {
        QAction *settings = new QAction(tr("Chart Settings..."), &menu);
        menu.insertAction(display, settings);
        settings->setObjectName(QStringLiteral("chartSettingsAction"));
        settings->setEnabled(m_controller->canEditFromCanvas(id));
        connect(settings, &QAction::triggered, this, [this, id]() {
            const auto *current = dynamic_cast<const ChartDefinition *>(m_controller->document().find(id));
            if (!current)
                return;
            ChartSettingsDialog dialog(m_controller, current->data(), views().isEmpty() ? nullptr : views().front());
            if (dialog.exec() == QDialog::Accepted)
                m_controller->setChart(id, dialog.data());
        });
    }
    if (sliderGroup && selectedElementIds().size() == 1) {
        QAction *settings = new QAction(tr("Parameter Panel Settings..."), &menu);
        menu.insertAction(display, settings);
        settings->setObjectName(QStringLiteral("sliderGroupSettingsAction"));
        settings->setEnabled(!m_editingLocked && m_controller->canEditFromCanvas(id));
        connect(settings, &QAction::triggered, this, [this, id]() {
            const auto *current = dynamic_cast<const SliderGroupDefinition *>(m_controller->document().find(id));
            if (!current)
                return;
            SliderGroupSettingsDialog dialog(m_controller, current->data(), views().isEmpty() ? nullptr : views().front());
            if (dialog.exec() == QDialog::Accepted)
                m_controller->setSliderGroup(id, dialog.data());
        });
    }
    menu.addSeparator();

    if (routed) {
        if (const auto *connector = dynamic_cast<const Connector *>(element)) {
            QMenu *polarityMenu = menu.addMenu(tr("Polarity"));
            polarityMenu->setObjectName(QStringLiteral("connectorPolarityMenu"));
            polarityMenu->setEnabled(!m_editingLocked && m_controller->canEditFromCanvas(id));
            auto *polarities = new QActionGroup(polarityMenu);
            polarities->setExclusive(true);
            const struct {
                QString text;
                ConnectorPolarity polarity;
            } polarityDefinitions[] = {
                {tr("None"), ConnectorPolarity::None},
                {tr("Positive (+)"), ConnectorPolarity::Positive},
                {tr("Negative (-)"), ConnectorPolarity::Negative}};
            for (const auto &definition : polarityDefinitions) {
                QAction *action = polarityMenu->addAction(definition.text);
                action->setCheckable(true);
                action->setChecked(connector->polarity() == definition.polarity);
                polarities->addAction(action);
                connect(action, &QAction::triggered, this, [this, id, polarity = definition.polarity]() {
                    const auto *current = dynamic_cast<const Connector *>(m_controller->document().find(id));
                    if (current)
                        m_controller->setConnectorAnnotations(id, polarity, current->hasDelayMark());
                });
            }
            QAction *delay = menu.addAction(tr("Delay mark"));
            delay->setObjectName(QStringLiteral("connectorDelayAction"));
            delay->setCheckable(true);
            delay->setChecked(connector->hasDelayMark());
            delay->setEnabled(!m_editingLocked && m_controller->canEditFromCanvas(id));
            connect(delay, &QAction::toggled, this, [this, id](bool checked) {
                const auto *current = dynamic_cast<const Connector *>(m_controller->document().find(id));
                if (current)
                    m_controller->setConnectorAnnotations(id, current->polarity(), checked);
            });
            menu.addSeparator();
        }
        QMenu *routeMenu = menu.addMenu(QIcon(QStringLiteral(":/icons/route-orthogonal.svg")), tr("Route type"));
        routeMenu->setEnabled(!m_editingLocked && m_controller->canEditFromCanvas(id));
        auto *modes = new QActionGroup(&menu);
        modes->setExclusive(true);
        const Route current = m_controller->document().view(m_controller->activeViewId()).route(id);
        const struct {
            QString text;
            RouteMode mode;
            const char *iconName;
        } definitions[] = {
            {tr("Straight"), RouteMode::Straight, "straight"},
            {tr("Orthogonal"), RouteMode::Orthogonal, "orthogonal"},
            {tr("Bezier"), RouteMode::Bezier, "bezier"}};
        for (const auto &definition : definitions) {
            if (routed->type() == FlowItem::Type && definition.mode == RouteMode::Orthogonal)
                continue;
            QAction *action = routeMenu->addAction(
                QIcon(QStringLiteral(":/icons/route-%1.svg").arg(QLatin1String(definition.iconName))), definition.text);
            action->setCheckable(true);
            action->setChecked(current.mode == definition.mode);
            modes->addAction(action);
            connect(action, &QAction::triggered, this, [this, mode = definition.mode]() {
                setSelectedRouteMode(mode);
            });
        }

        QAction *reset = routeMenu->addAction(QIcon(QStringLiteral(":/icons/route-reset.svg")), tr("Reset automatic route"));
        reset->setEnabled(!m_editingLocked && m_controller->canEditFromCanvas(id));
        connect(reset, &QAction::triggered, this, &DiagramScene::resetSelectedRoute);
        QAction *locked = routeMenu->addAction(QIcon(QStringLiteral(":/icons/route-lock.svg")), tr("Lock route"));
        locked->setEnabled(!m_editingLocked && m_controller->canEditFromCanvas(id));
        locked->setCheckable(true);
        locked->setChecked(current.locked);
        connect(locked, &QAction::toggled, this, [this, id](bool checked) {
            if (!m_controller)
                return;
            Route route = m_controller->document().view(m_controller->activeViewId()).route(id);
            route.locked = checked;
            m_controller->setRoute(id, route);
        });
        menu.addSeparator();
    }
    if (const auto *loop = dynamic_cast<const LoopIdentifier *>(element)) {
        QMenu *typeMenu = menu.addMenu(tr("Loop type"));
        typeMenu->setObjectName(QStringLiteral("loopTypeMenu"));
        typeMenu->setEnabled(!m_editingLocked && m_controller->canEditFromCanvas(id));
        auto *types = new QActionGroup(typeMenu);
        types->setExclusive(true);
        const struct {
            QString text;
            LoopKind kind;
        } typeDefinitions[] = {
            {tr("Loop identifier"), LoopKind::Generic},
            {tr("Reinforcing loop"), LoopKind::Reinforcing},
            {tr("Balancing loop"), LoopKind::Balancing}};
        for (const auto &definition : typeDefinitions) {
            QAction *action = typeMenu->addAction(definition.text);
            action->setCheckable(true);
            action->setChecked(loop->loopKind() == definition.kind);
            types->addAction(action);
            connect(action, &QAction::triggered, this, [this, id, kind = definition.kind]() {
                const auto *current = dynamic_cast<const LoopIdentifier *>(m_controller->document().find(id));
                if (current)
                    m_controller->setLoopIdentifier(id, kind, current->direction(), current->name());
            });
        }
        QMenu *directionMenu = menu.addMenu(tr("Loop direction"));
        directionMenu->setObjectName(QStringLiteral("loopDirectionMenu"));
        directionMenu->setEnabled(!m_editingLocked && m_controller->canEditFromCanvas(id));
        auto *directions = new QActionGroup(directionMenu);
        directions->setExclusive(true);
        const struct {
            QString text;
            LoopDirection direction;
        } directionDefinitions[] = {
            {tr("Clockwise"), LoopDirection::Clockwise},
            {tr("Counterclockwise"), LoopDirection::CounterClockwise}};
        for (const auto &definition : directionDefinitions) {
            QAction *action = directionMenu->addAction(definition.text);
            action->setCheckable(true);
            action->setChecked(loop->direction() == definition.direction);
            directions->addAction(action);
            connect(action, &QAction::triggered, this, [this, id, direction = definition.direction]() {
                const auto *current = dynamic_cast<const LoopIdentifier *>(m_controller->document().find(id));
                if (current)
                    m_controller->setLoopIdentifier(id, current->loopKind(), direction, current->name());
            });
        }
        menu.addSeparator();
    }
    QMenu *layerMenu = menu.addMenu(tr("Move to Layer"));
    layerMenu->setObjectName(QStringLiteral("moveToLayerMenu"));
    layerMenu->setEnabled(!m_editingLocked && m_controller->canEditFromCanvas(id));
    for (const LayerData &layer : m_controller->document().view(m_controller->activeViewId()).layers()) {
        QAction *action = layerMenu->addAction(layer.name);
        action->setCheckable(true);
        action->setChecked(m_controller->document().view(m_controller->activeViewId()).layerId(id) == layer.id);
        action->setEnabled(!layer.locked);
        connect(action, &QAction::triggered, this, [this, id, layerId = layer.id]() {
            m_controller->setElementsLayer(selectedElementIds(), layerId);
        });
    }
    if ((chart || sliderGroup) && selectedElementIds().size() == 1) {
        QMenu *copyLayerMenu = menu.addMenu(tr("Copy to Layer"));
        copyLayerMenu->setObjectName(QStringLiteral("copyToLayerMenu"));
        copyLayerMenu->setEnabled(!m_editingLocked && m_controller->canEditFromCanvas(id));
        for (const LayerData &layer : m_controller->document().view(m_controller->activeViewId()).layers()) {
            QAction *action = copyLayerMenu->addAction(layer.name);
            action->setEnabled(layer.visible && !layer.locked);
            connect(action, &QAction::triggered, this, [this, layerId = layer.id, id, isChart = chart != nullptr]() {
                const EntityId created = isChart ? m_controller->copyChartToLayer(id, layerId)
                    : m_controller->copySliderGroupToLayer(id, layerId);
                if (!created)
                    return;
                clearSelection();
                if (DiagramItem *copy = this->item(created))
                    copy->setSelected(true);
            });
        }
    }
    QMenu *copyViewMenu = menu.addMenu(tr("Add to View"));
    copyViewMenu->setObjectName(QStringLiteral("addToViewMenu"));
    for (const ViewDefinition *view : m_controller->document().views()) {
        if (view->id() == m_controller->activeViewId())
            continue;
        QAction *action = copyViewMenu->addAction(view->name());
        action->setData(static_cast<qulonglong>(view->id()));
        connect(action, &QAction::triggered, this, [this, target = view->id()]() {
            addSelectedToView(target);
        });
    }
    copyViewMenu->setEnabled(!m_editingLocked && !selectedElementIds().isEmpty()
        && !copyViewMenu->actions().isEmpty());
    menu.addSeparator();
    QAction *remove = menu.addAction(QIcon(QStringLiteral(":/icons/remove-from-view.svg")), tr("Remove from View"));
    remove->setObjectName(QStringLiteral("removeFromViewAction"));
    remove->setEnabled(!m_editingLocked && m_controller->canEditFromCanvas(id));
    connect(remove, &QAction::triggered, this, &DiagramScene::removeSelected);
    bool hasModelSelection = false;
    for (EntityId selected : selectedElementIds()) {
        if (dynamic_cast<const ModelElement *>(m_controller->document().find(selected)))
            hasModelSelection = true;
    }
    if (hasModelSelection) {
        QAction *removeFromModel = menu.addAction(QIcon(QStringLiteral(":/icons/delete.svg")), tr("Delete from Model..."));
        removeFromModel->setObjectName(QStringLiteral("deleteFromModelAction"));
        removeFromModel->setEnabled(!m_editingLocked);
        connect(removeFromModel, &QAction::triggered, this, &DiagramScene::deleteSelectedFromModel);
    }
    menu.addSeparator();
    addEditingLockAction(menu);
    menu.exec(event->screenPos());
    event->accept();
}

void DiagramScene::mouseDoubleClickEvent(QGraphicsSceneMouseEvent *event)
{
    if (!m_controller || m_editingLocked) {
        QGraphicsScene::mouseDoubleClickEvent(event);
        return;
    }
    auto *item = dynamic_cast<DiagramItem *>(itemAt(event->scenePos(), QTransform()));
    const DocumentElement *element = item ? m_controller->document().find(item->id()) : nullptr;
    if (event->button() == Qt::LeftButton && element && element->kind() == ElementKind::LoopIdentifier) {
        emit displayPropertiesRequested(item->id());
        event->accept();
        return;
    }
    auto *routed = dynamic_cast<RoutedItem *>(item);
    if (routed && m_controller->canEditFromCanvas(routed->id())
        && (routed->type() != FlowItem::Type || routed->route().mode == RouteMode::Bezier)) {
        Route route = m_controller->document().view(m_controller->activeViewId()).route(routed->id());
        const QPointF point = snapPoint(event->scenePos());
        route.controlPoints.push_back(routed->routePointFromScene(point));
        makeControlPointsManual(route);
        m_controller->setRoute(routed->id(), route);
        event->accept();
        return;
    }
    QGraphicsScene::mouseDoubleClickEvent(event);
}

void DiagramScene::rebuildActiveView()
{
    if (!m_controller)
        return;
    m_bulkClear = true;
    finishInlineEdit(false);
    clearLinkHighlights();
    m_controlHandles.clear();
    m_obstacles.clear();
    m_rubberLine = nullptr;
    m_endpointPreviewItem.clear();
    m_endpointTarget.clear();
    m_parameterEditor.clear();
    m_parameterControl.clear();
    clearCreationPreview();
    clearCopyGhosts();
    m_items.clear();
    m_sceneLayers.clear();
    m_assistLayer = nullptr;
    clear();
    syncSceneLayers();
    m_bulkClear = false;
    m_connectionSource = 0;
    m_areaSelecting = false;
    QVector<EntityId> ids;
    for (const DocumentElement *element : m_controller->document().view(m_controller->activeViewId()).projectedElements())
        ids.push_back(element->id());
    createCanvasItems(std::move(ids));
    refreshVisibility();
    updateSceneRect();
    syncParameterEditor();
}

void DiagramScene::setInteractiveSimulationValues(bool active, const QHash<EntityId, double> &values,
    const QSet<EntityId> &heldIds)
{
    if (m_interactiveValueEditor)
        finishInteractiveValueEdit(false);
    m_simulationValuesActive = active;
    m_simulationValues = values;
    m_simulationHeldIds = heldIds;
    for (DiagramItem *item : m_items)
        updateItemSimulationValue(item);
}

void DiagramScene::updateItemSimulationValue(DiagramItem *item)
{
    if (!item)
        return;
    const EntityId id = item->id();
    const std::optional<double> value = m_simulationValuesActive && m_simulationValues.contains(id)
        ? std::optional<double>(m_simulationValues.value(id)) : std::nullopt;
    const bool held = m_simulationValuesActive && m_simulationHeldIds.contains(id);
    if (auto *variable = dynamic_cast<VariableItem *>(item)) {
        variable->setValueHeld(held);
        if (variable->setSimulationValue(value, m_simulationValuesActive))
            updateDependentRoutes(id);
    } else if (auto *flow = dynamic_cast<FlowItem *>(item)) {
        flow->setValueHeld(held);
        if (flow->setSimulationValue(value, m_simulationValuesActive))
            updateDependentRoutes(id);
    }
}

void DiagramScene::beginInteractiveValueEdit(DiagramItem *item)
{
    if (!m_simulationValuesActive || !item)
        return;
    std::optional<double> value;
    QRectF valueRect;
    if (auto *variable = dynamic_cast<VariableItem *>(item)) {
        value = variable->currentDisplayValue();
        valueRect = variable->valueRect();
    } else if (auto *flow = dynamic_cast<FlowItem *>(item)) {
        value = flow->simulationValue();
        valueRect = flow->valueRect();
    }
    if (!value || valueRect.isEmpty())
        return;
    finishInteractiveValueEdit(false);
    const QRectF editorRect = item->mapToScene(valueRect).boundingRect().adjusted(-2.0, -2.0, 2.0, 2.0);
    auto *panel = new QWidget;
    auto *layout = new QHBoxLayout(panel);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->setSpacing(2);
    auto *editor = new QLineEdit(panel);
    editor->setObjectName(QStringLiteral("interactiveValueEditor"));
    auto *validator = new QDoubleValidator(editor);
    validator->setLocale(QLocale::C);
    validator->setNotation(QDoubleValidator::ScientificNotation);
    editor->setValidator(validator);
    editor->setText(QString::number(*value, 'g', 15));
    layout->addWidget(editor, 1);
    auto *holdButton = new QToolButton(panel);
    holdButton->setObjectName(QStringLiteral("interactiveHoldButton"));
    holdButton->setCursor(Qt::PointingHandCursor);
    const bool held = m_simulationHeldIds.contains(item->id());
    holdButton->setCheckable(true);
    holdButton->setChecked(held);
    holdButton->setIcon(QIcon(held ? QStringLiteral(":/icons/hold.svg") : QStringLiteral(":/icons/unhold.svg")));
    holdButton->setToolTip(held ? tr("Unhold current value") : tr("Hold current value"));
    layout->addWidget(holdButton);
    panel->resize(qMax(150, editorRect.size().toSize().width() + 28), qMax(28, editorRect.size().toSize().height()));
    auto *proxy = new QGraphicsProxyWidget;
    proxy->setWidget(panel);
    proxy->setPos(editorRect.topLeft());
    proxy->setZValue(40.0);
    addItem(proxy);
    m_interactiveValueEditor = proxy;
    m_interactiveLineEdit = editor;
    m_interactiveValueEditId = item->id();
    m_interactiveValueReturnPressed = false;
    connect(editor, &QLineEdit::returnPressed, this, [this]() {
        m_interactiveValueReturnPressed = true;
    });
    connect(editor, &QLineEdit::editingFinished, this, [this, holdButton]() {
        if (QApplication::focusWidget() == holdButton)
            return;
        finishInteractiveValueEdit(m_interactiveValueReturnPressed);
    });
    connect(holdButton, &QToolButton::clicked, this, [this, editor, held, id = item->id()]() {
        bool valid = false;
        const double value = editor->text().toDouble(&valid);
        if (!valid || !std::isfinite(value))
            return;
        emit interactiveValueEdited(id, value);
        emit interactiveHoldChanged(id, !held);
    });
    editor->installEventFilter(this);
    editor->setFocus(Qt::MouseFocusReason);
    editor->selectAll();
}

void DiagramScene::finishInteractiveValueEdit(bool commit)
{
    if (!m_interactiveValueEditor) {
        m_interactiveValueEditId = 0;
        m_interactiveValueReturnPressed = false;
        m_interactiveLineEdit.clear();
        return;
    }
    QGraphicsProxyWidget *proxy = m_interactiveValueEditor;
    QLineEdit *editor = m_interactiveLineEdit;
    m_interactiveValueEditor.clear();
    m_interactiveLineEdit.clear();
    const EntityId id = m_interactiveValueEditId;
    m_interactiveValueEditId = 0;
    m_interactiveValueReturnPressed = false;
    bool valid = false;
    const double value = editor ? editor->text().toDouble(&valid) : 0.0;
    valid = valid && std::isfinite(value);
    removeItem(proxy);
    proxy->deleteLater();
    if (commit && valid)
        emit interactiveValueEdited(id, value);
}

void DiagramScene::applyChangeNotification(const ChangeNotification &notification)
{
    clearLinkHighlights();
    if (!m_controller)
        return;
    if (notification.documentReset) {
        rebuildActiveView();
        return;
    }
    const auto *selectedVariable = dynamic_cast<VariableItem *>(selectedItems().value(0));
    if (selectedVariable && (notification.updated.contains(selectedVariable->id())
            || notification.removed.contains(selectedVariable->id()) || notification.layersChanged))
        syncParameterEditor();
    if (notification.added.isEmpty() && notification.removed.isEmpty() && notification.diagramUpdated.isEmpty()
        && !notification.layersChanged)
        return;
    if (notification.layersChanged)
        syncSceneLayers();
    if (!notification.removed.isEmpty())

    for (EntityId id : notification.removed) {
        if (id == m_inlineEditId)
            finishInlineEdit(false);
        m_obstacles.remove(id);
        DiagramItem *item = m_items.take(id);
        delete item;
    }
    createCanvasItems(notification.added);
    for (EntityId id : notification.diagramUpdated) {
        DiagramItem *item = m_items.value(id);
        const DocumentElement *element = m_controller->document().find(id);
        if (!item || !element)
            continue;
        const QPointF position = QPointF(m_controller->document().view(m_controller->activeViewId()).position(id).x,
                                         m_controller->document().view(m_controller->activeViewId()).position(id).y);
        if (auto *variable = dynamic_cast<VariableItem *>(item)) {
            variable->refresh(*static_cast<const ModelElement *>(element), position);
            m_obstacles.upsert(id, variable->sceneBoundingRect().adjusted(-12.0, -12.0, 12.0, 12.0));
        } else if (auto *chart = dynamic_cast<ChartItem *>(item)) {
            chart->refresh(*static_cast<const ChartDefinition *>(element), m_controller->document(), position);
            m_obstacles.upsert(id, chart->sceneBoundingRect().adjusted(-12.0, -12.0, 12.0, 12.0));
        } else if (auto *group = dynamic_cast<SliderGroupItem *>(item)) {
            group->refresh(*static_cast<const SliderGroupDefinition *>(element), position);
            m_obstacles.upsert(id, group->sceneBoundingRect().adjusted(-12.0, -12.0, 12.0, 12.0));
        } else if (auto *view = dynamic_cast<ViewObjectItem *>(item)) {
            view->refresh(*static_cast<const ViewElement *>(element), position);
            m_obstacles.upsert(id, view->sceneBoundingRect().adjusted(-12.0, -12.0, 12.0, 12.0));
        } else if (auto *flow = dynamic_cast<FlowItem *>(item)) {
            const auto &value = static_cast<const Flow &>(*element);
            flow->refresh(value, m_items.value(value.endpoints().from), m_items.value(value.endpoints().to), position);
            flow->setRoute(m_controller->document().view(m_controller->activeViewId()).route(id));
        } else if (auto *arrow = dynamic_cast<ArrowItem *>(item)) {
            const auto &value = static_cast<const Connector &>(*element);
            arrow->refresh(value);
            arrow->rebind(m_items.value(value.from()), m_items.value(value.to()));
            arrow->setRoute(m_controller->document().view(m_controller->activeViewId()).route(id));
            updateAutomaticRoute(arrow);
        }
        item->setFontStyle(m_controller->document().view(m_controller->activeViewId()).fontStyle(id));
        updateDependentRoutes(id);
    }
    refreshVisibility();
    pruneSceneLayers();
    syncControlPoints();
    updateSceneRect();
}

bool DiagramScene::elementVisible(EntityId id) const
{
    const LayerData *layer = m_controller->document().view(m_controller->activeViewId()).findLayer(m_controller->document().view(m_controller->activeViewId()).layerId(id));
    return layer && layer->visible;
}

bool DiagramScene::elementSelectable(EntityId id) const
{
    const LayerData *layer = m_controller->document().view(m_controller->activeViewId()).findLayer(m_controller->document().view(m_controller->activeViewId()).layerId(id));
    return layer && layer->selectable;
}

void DiagramScene::syncSceneLayers()
{
    if (!m_controller)
        return;
    const auto &layers = m_controller->document().view(m_controller->activeViewId()).layers();
    for (int index = 0; index < layers.size(); ++index) {
        const LayerData &layer = layers[index];
        ::SceneLayer *sceneLayer = m_sceneLayers.value(layer.id);
        if (!sceneLayer) {
            sceneLayer = new ::SceneLayer(layer.id);
            addItem(sceneLayer);
            m_sceneLayers.insert(layer.id, sceneLayer);
        }
        sceneLayer->setVisible(layer.visible);
        sceneLayer->setZValue(-1000000.0 + (layers.size() - index) * 1000.0);
    }
    if (!m_assistLayer) {
        m_assistLayer = new ::SceneLayer;
        m_assistLayer->setZValue(5.0);
        addItem(m_assistLayer);
    }
    m_assistLayer->setVisible(true);
}

void DiagramScene::assignItemLayer(DiagramItem *item)
{
    if (!item || !m_controller)
        return;
    const LayerId layerId = m_controller->document().view(m_controller->activeViewId()).layerId(item->id());
    ::SceneLayer *target = m_sceneLayers.value(layerId);
    if (!target)
        return;
    QGraphicsItem *current = item->parentItem();
    if (current == target)
        return;
    item->setParentItem(target);
}

void DiagramScene::pruneSceneLayers()
{
    for (auto it = m_sceneLayers.begin(); it != m_sceneLayers.end();) {
        if (m_controller && m_controller->document().view(m_controller->activeViewId()).findLayer(it.key())) {
            ++it;
            continue;
        }
        ::SceneLayer *layer = it.value();
        it = m_sceneLayers.erase(it);
        delete layer;
    }
}

void DiagramScene::refreshVisibility()
{
    if (!m_controller)
        return;
    for (auto it = m_items.begin(); it != m_items.end(); ++it) {
        DiagramItem *item = it.value();
        assignItemLayer(item);
        bool visible = elementVisible(it.key());
        bool selectable = elementSelectable(it.key());
        if (auto *routed = dynamic_cast<RoutedItem *>(item)) {
            if (routed->from()) {
                visible = visible && elementVisible(routed->from()->id());
                selectable = selectable && elementSelectable(routed->from()->id());
            }
            if (routed->to()) {
                visible = visible && elementVisible(routed->to()->id());
                selectable = selectable && elementSelectable(routed->to()->id());
            }
        }
        item->setVisible(visible);
        item->setFlag(QGraphicsItem::ItemIsSelectable, selectable);
        if (auto *group = dynamic_cast<SliderGroupItem *>(item))
            group->setReadOnly(!m_controller->canEditFromCanvas(it.key()));
        if (!dynamic_cast<RoutedItem *>(item))
            item->setFlag(QGraphicsItem::ItemIsMovable, !m_editingLocked && m_controller->canEditFromCanvas(it.key()));
        if ((!visible || !selectable) && item->isSelected())
            item->setSelected(false);
    }
    for (ControlPointHandle *handle : m_controlHandles)
        handle->setEnabled(!m_editingLocked && m_controller->canEditFromCanvas(handle->routeId()));
    syncChartResizeHandles();
}

DiagramItem *DiagramScene::createCanvasItem(EntityId id)
{
    if (!m_controller)
        return nullptr;
    const DocumentElement *element = m_controller->document().find(id);
    if (!element || !m_controller->document().view(m_controller->activeViewId()).isProjected(id) || m_items.contains(id))
        return m_items.value(id);
    const Vec2 positionValue = m_controller->document().view(m_controller->activeViewId()).position(id);
    const QPointF position(positionValue.x, positionValue.y);
    DiagramItem *item = nullptr;
    if (element->kind() == ElementKind::Flow) {
        const auto &flow = static_cast<const Flow &>(*element);
        item = new FlowItem(flow, m_items.value(flow.endpoints().from), m_items.value(flow.endpoints().to),
                            m_controller->document().view(m_controller->activeViewId()).route(id), position);
    } else if (element->kind() == ElementKind::Connector) {
        const auto &connector = static_cast<const Connector &>(*element);
        auto *arrow = new ArrowItem(id, m_items.value(connector.from()), m_items.value(connector.to()),
            m_controller->document().view(m_controller->activeViewId()).route(id));
        arrow->refresh(connector);
        item = arrow;
    } else if (element->kind() == ElementKind::Chart) {
        item = new ChartItem(*static_cast<const ChartDefinition *>(element), m_controller->document(), position);
    } else if (element->kind() == ElementKind::SliderGroup) {
        item = new SliderGroupItem(*static_cast<const SliderGroupDefinition *>(element), m_controller, position);
    } else if (const auto *model = dynamic_cast<const ModelElement *>(element)) {
        item = new VariableItem(*model, position);
    } else {
        item = new ViewObjectItem(*static_cast<const ViewElement *>(element), position);
    }
    item->setFontStyle(m_controller->document().view(m_controller->activeViewId()).fontStyle(id));
    if (!dynamic_cast<RoutedItem *>(item))
        item->setFlag(QGraphicsItem::ItemIsMovable, !m_editingLocked);
    addItem(item);
    m_items.insert(id, item);
    updateItemSimulationValue(item);
    assignItemLayer(item);
    if (!dynamic_cast<RoutedItem *>(item)) {
        m_obstacles.upsert(id, item->sceneBoundingRect().adjusted(-12.0, -12.0, 12.0, 12.0));
        connect(item, &DiagramItem::positionChanged, this, [this](EntityId id, const QPointF &) {
            updateDependentRoutes(id);
            syncParameterEditor();
        });
        connect(item, &DiagramItem::moveFinished, this, &DiagramScene::finishMove);
        if (auto *canvas = qobject_cast<CanvasWidgetItem *>(item)) {
            connect(canvas, &CanvasWidgetItem::resizeFinished, this,
                [this](CanvasWidgetItem *item, const QPointF &position) {
                    if (m_controller)
                        item->commitResize(m_controller, position);
                });
        }
    } else {
        updateAutomaticRoute(static_cast<RoutedItem *>(item));
    }
    return item;
}

void DiagramScene::createCanvasItems(QVector<EntityId> ids)
{
    if (!m_controller)
        return;
    std::sort(ids.begin(), ids.end(), [this](EntityId left, EntityId right) {
        const ElementKind leftKind = m_controller->document().find(left)->kind();
        const ElementKind rightKind = m_controller->document().find(right)->kind();
        const int leftRank = creationRank(leftKind);
        const int rightRank = creationRank(rightKind);
        return leftRank != rightRank ? leftRank < rightRank : left < right;
    });
    for (EntityId id : ids)
        createCanvasItem(id);
}

void DiagramScene::updateDependentRoutes(EntityId id)
{
    QVector<EntityId> updatedFlows;
    for (DiagramItem *item : m_items) {
        if (auto *flow = dynamic_cast<FlowItem *>(item); flow && flow->connects(id)) {
            flow->updatePosition();
            updatedFlows.push_back(flow->id());
        }
    }
    for (DiagramItem *item : m_items) {
        auto *arrow = dynamic_cast<ArrowItem *>(item);
        if (!arrow)
            continue;
        const bool dependsOnMovedFlow = std::any_of(updatedFlows.begin(), updatedFlows.end(),
            [arrow](EntityId flowId) { return arrow->connects(flowId); });
        if (arrow->connects(id) || dependsOnMovedFlow) {
            arrow->updatePosition();
            updateAutomaticRoute(arrow);
        }
    }
    syncControlPoints();
}

RoutedItem *DiagramScene::selectedRoutedItem() const
{
    const QList<QGraphicsItem *> selection = selectedItems();
    return !m_areaSelecting && selection.size() == 1 ? dynamic_cast<RoutedItem *>(selection.front()) : nullptr;
}

void DiagramScene::updateControlHandle(int handleIndex, EntityId id, int pointIndex,
    ControlPointHandle::Role role, const QPointF &position)
{
    if (handleIndex == m_controlHandles.size()) {
        auto *handle = new ControlPointHandle(id, pointIndex, role, position);
        addItem(handle);
        m_controlHandles.append(handle);
        connect(handle, &ControlPointHandle::moved, this, &DiagramScene::previewControlPoint);
        connect(handle, &ControlPointHandle::finished, this, &DiagramScene::finishControlPoint);
        connect(handle, &ControlPointHandle::removeRequested, this, &DiagramScene::removeControlPoint);
    }
    {
        const QSignalBlocker blocker(m_controlHandles[handleIndex]);
        m_controlHandles[handleIndex]->assign(id, pointIndex, role, position);
    }
    m_controlHandles[handleIndex]->setEnabled(!m_editingLocked && m_controller->canEditFromCanvas(m_controlHandles[handleIndex]->routeId()));
}

void DiagramScene::syncChartResizeHandles()
{
    const QList<QGraphicsItem *> selection = selectedItems();
    for (auto it = m_items.constBegin(); it != m_items.constEnd(); ++it) {
        auto *canvas = qobject_cast<CanvasWidgetItem *>(it.value());
        if (!canvas)
            continue;
        const bool active = selection.size() == 1
            && (selection.front() == canvas || canvas->ownsResizeHandle(selection.front()))
            && (canvas->flags() & QGraphicsItem::ItemIsMovable);
        canvas->setResizeHandlesActive(active);
    }
}

void DiagramScene::syncControlPoints()
{
    if (m_bulkClear)
        return;
    RoutedItem *selected = m_editingLocked ? nullptr : selectedRoutedItem();
    if (selected && m_controller && !m_controller->canEditFromCanvas(selected->id()))
        selected = nullptr;
    const Route route = selected && m_controller ? m_controller->document().view(m_controller->activeViewId()).route(selected->id()) : Route();
    int required = 0;


    if (selected) {
        const QPainterPath path = selected->geometryPath();
        if (selected->from() && !path.isEmpty())
            updateControlHandle(required++, selected->id(), -1, ControlPointHandle::Role::Source, path.pointAtPercent(0.0));
        if (selected->to() && !path.isEmpty())
            updateControlHandle(required++, selected->id(), -2, ControlPointHandle::Role::Target, path.pointAtPercent(1.0));
        if (route.mode != RouteMode::Straight && !selected->previewing()) {
            for (std::size_t index = 0; index < route.controlPoints.size(); ++index) {
                const RoutePoint &point = route.controlPoints[index];
                if (point.automatic && route.mode != RouteMode::Bezier)
                    continue;
                const QPointF position = route.mode == RouteMode::Bezier
                    ? selected->curveHandlePosition(point) : selected->scenePoint(point);
                updateControlHandle(required++, selected->id(), static_cast<int>(index),
                             ControlPointHandle::Role::ControlPoint, position);
            }
        }
    }
    for (int index = required; index < m_controlHandles.size(); ++index)
        m_controlHandles[index]->hide();
}

void DiagramScene::repositionPeerHandles(RoutedItem *item, int draggedIndex, ControlPointHandle::Role draggedRole)
{
    const QPainterPath path = item->geometryPath();
    const Route route = item->route();
    for (ControlPointHandle *handle : m_controlHandles) {
        if (!handle->isVisible() || handle->routeId() != item->id())
            continue;
        if (handle->index() == draggedIndex && handle->role() == draggedRole)
            continue;
        const QSignalBlocker blocker(handle);
        if (handle->role() == ControlPointHandle::Role::Source && !path.isEmpty())
            handle->assign(item->id(), -1, ControlPointHandle::Role::Source, path.pointAtPercent(0.0));
        else if (handle->role() == ControlPointHandle::Role::Target && !path.isEmpty())
            handle->assign(item->id(), -2, ControlPointHandle::Role::Target, path.pointAtPercent(1.0));
        else if (handle->role() == ControlPointHandle::Role::ControlPoint
            && handle->index() >= 0 && handle->index() < static_cast<int>(route.controlPoints.size()))
            handle->assign(item->id(), handle->index(), ControlPointHandle::Role::ControlPoint,
                route.mode == RouteMode::Bezier
                    ? item->curveHandlePosition(route.controlPoints[handle->index()])
                    : item->scenePoint(route.controlPoints[handle->index()]));
    }
}

void DiagramScene::previewControlPoint(EntityId id, int index, const QPointF &position)
{
    if (!m_controller || m_editingLocked || !m_controller->canEditFromCanvas(id))
        return;
    if (index < 0) {
        auto *item = dynamic_cast<RoutedItem *>(m_items.value(id));
        if (!item || (index != -1 && index != -2))
            return;
        m_endpointPreviewItem = item;
        m_endpointPreviewItem->previewEndpoint(index, position);
        setEndpointTarget(connectionEndpointAt(*this, position, dynamic_cast<ArrowItem *>(item) != nullptr));
        repositionPeerHandles(item, index, index == -1 ? ControlPointHandle::Role::Source : ControlPointHandle::Role::Target);
        updateDependentRoutes(id);
        return;
    }
    auto *item = dynamic_cast<RoutedItem *>(m_items.value(id));
    if (!item)
        return;
    Route route = m_controller->document().view(m_controller->activeViewId()).route(id);
    if (index >= static_cast<int>(route.controlPoints.size()))
        return;
    route.controlPoints[static_cast<std::size_t>(index)] = route.mode == RouteMode::Bezier
        ? item->curveHandleToRoutePoint(position) : item->routePointFromScene(position);
    makeControlPointsManual(route);
    item->setRoute(route);
    repositionPeerHandles(item, index, ControlPointHandle::Role::ControlPoint);
}

void DiagramScene::finishControlPoint(EntityId id, int index, const QPointF &position)
{
    if (!m_controller || m_editingLocked || !m_controller->canEditFromCanvas(id))
        return;
    auto *item = dynamic_cast<RoutedItem *>(m_items.value(id));
    const DocumentElement *element = m_controller->document().find(id);
    if (!item || !element)
        return;
    if (index < 0)
        cancelEndpointPreview();
    if (index >= 0) {
        Route route = m_controller->document().view(m_controller->activeViewId()).route(id);
        if (index >= static_cast<int>(route.controlPoints.size()))
            return;
        const QPointF snapped = snapPoint(position);
        route.controlPoints[static_cast<std::size_t>(index)] = route.mode == RouteMode::Bezier
            ? item->curveHandleToRoutePoint(snapped) : item->routePointFromScene(snapped);
        makeControlPointsManual(route);
        m_controller->setRoute(id, route);
        return;
    }

    DiagramItem *target = connectionEndpointAt(*this, position, element->kind() == ElementKind::Connector);
    if (!target) {
        syncControlPoints();
        return;
    }
    bool restored = false;
    if (element->kind() == ElementKind::Flow) {
        const auto &flow = static_cast<const Flow &>(*element);
        const EntityId from = index == -1 ? target->id() : flow.endpoints().from;
        const EntityId to = index == -2 ? target->id() : flow.endpoints().to;
        restored = m_controller->reconnectFlow(id, from, to);
    } else {
        const auto &connector = static_cast<const Connector &>(*element);
        const EntityId from = index == -1 ? target->id() : connector.from();
        const EntityId to = index == -2 ? target->id() : connector.to();
        restored = m_controller->reconnectConnector(id, from, to);
    }
    if (!restored)
        syncControlPoints();
}

void DiagramScene::removeControlPoint(EntityId id, int index)
{
    if (!m_controller || m_editingLocked || !m_controller->canEditFromCanvas(id))
        return;
    Route route = m_controller->document().view(m_controller->activeViewId()).route(id);
    if (index < 0 || index >= static_cast<int>(route.controlPoints.size()))
        return;
    route.controlPoints.erase(route.controlPoints.begin() + index);
    makeControlPointsManual(route);
    m_controller->setRoute(id, route);
}

void DiagramScene::setEndpointTarget(DiagramItem *target)
{
    if (m_endpointTarget == target)
        return;
    if (m_endpointTarget)
        m_endpointTarget->setEndpointTargetHighlighted(false);
    m_endpointTarget = target;
    if (m_endpointTarget)
        m_endpointTarget->setEndpointTargetHighlighted(true);
}

void DiagramScene::finishConnection(const QPointF &scenePos)
{
    DiagramItem *target = connectionEndpointAt(*this, scenePos, m_tool == Tool::Connect);
    const bool invalidFlowTarget = m_tool == Tool::AddFlow && target && !isFlowEndpoint(target);
    const bool differentTarget = target && target->id() != m_connectionSource && !invalidFlowTarget;
    EntityId created = 0;
    if (m_controller && m_tool == Tool::AddFlow && !invalidFlowTarget && (!target || differentTarget)) {
        const std::optional<QPointF> fromPosition = m_connectionSource == 0
            ? std::optional<QPointF>(m_connectionStart) : std::nullopt;
        const std::optional<QPointF> toPosition = !target
            ? std::optional<QPointF>(snapPoint(scenePos)) : std::nullopt;
        created = m_controller->createFlow(m_connectionSource, target ? target->id() : 0, fromPosition, toPosition);
    } else if (m_controller && m_tool == Tool::Connect && differentTarget) {
        created = m_controller->createConnector(m_connectionSource, target->id(), m_creationPolarity);
    }
    if (created != 0) {
        clearSelection();
        if (DiagramItem *item = m_items.value(created))
            item->setSelected(true);
    }
    cancelRubberLine();
    m_connectionSource = 0;
    emit editingFinished();
}

void DiagramScene::cancelRubberLine()
{
    setEndpointTarget(nullptr);
    if (!m_rubberLine)
        return;
    removeItem(m_rubberLine);
    delete m_rubberLine;
    m_rubberLine = nullptr;
}

void DiagramScene::cancelEndpointPreview()
{
    setEndpointTarget(nullptr);
    if (m_endpointPreviewItem) {
        RoutedItem *item = m_endpointPreviewItem;
        const EntityId id = item->id();
        m_endpointPreviewItem.clear();
        item->clearEndpointPreview();
        updateDependentRoutes(id);
        return;
    }
    syncControlPoints();
}

bool DiagramScene::eventFilter(QObject *watched, QEvent *event)
{
    if (m_interactiveValueEditor && watched == m_interactiveLineEdit
        && event->type() == QEvent::KeyPress && static_cast<QKeyEvent *>(event)->key() == Qt::Key_Escape) {
        finishInteractiveValueEdit(false);
        return true;
    }
    if (m_inlineEditor && watched == m_inlineEditor->widget()
        && event->type() == QEvent::KeyPress && static_cast<QKeyEvent *>(event)->key() == Qt::Key_Escape) {
        finishInlineEdit(false);
        return true;
    }
    return QGraphicsScene::eventFilter(watched, event);
}

void DiagramScene::beginInlineEdit(DiagramItem *item)
{
    if (!m_controller || m_editingLocked)
        return;
    const DocumentElement *element = item ? m_controller->document().find(item->id()) : nullptr;
    const auto *model = dynamic_cast<const ModelElement *>(element);
    const auto *comment = dynamic_cast<const Comment *>(element);
    if ((!model && !comment) || item->labelRect().isEmpty())
        return;
    finishInlineEdit(true);
    const QRectF editorRect = item->mapToScene(item->labelRect()).boundingRect().adjusted(-2.0, -2.0, 2.0, 2.0);
    auto *proxy = new QGraphicsProxyWidget;
    auto *editor = new QLineEdit;
    editor->setObjectName(comment ? QStringLiteral("inlineCommentEditor") : QStringLiteral("inlineNameEditor"));
    editor->setFont(item->labelFont());
    editor->setStyleSheet(QStringLiteral("QLineEdit { border: 2px solid %1; border-radius: 4px; padding: 2px 4px; background: %2; color: %3; }")
        .arg(diagram_palette::SelectionColor.name(), diagram_palette::EntityFillColor.name(), diagram_palette::EntityTextColor.name()));
    editor->setText(comment ? comment->content() : model->displayName());
    editor->resize(editorRect.size().toSize());
    proxy->setWidget(editor);
    proxy->setPos(editorRect.topLeft());
    proxy->setZValue(30.0);
    addItem(proxy);
    m_inlineEditor = proxy;
    m_inlineEditId = item->id();
    clearSelection();
    item->setSelected(true);
    connect(editor, &QLineEdit::editingFinished, this, [this]() {
        finishInlineEdit(true);
    });
    connect(editor, &QLineEdit::textChanged, this, [this, editor]() {
        QToolTip::hideText();
        editor->setToolTip(QString());
    });
    editor->installEventFilter(this);
    editor->setFocus(Qt::MouseFocusReason);
    editor->selectAll();
}

void DiagramScene::finishInlineEdit(bool commit)
{
    if (!m_inlineEditor) {
        m_inlineEditId = 0;
        return;
    }
    QGraphicsProxyWidget *proxy = m_inlineEditor;
    auto *editor = qobject_cast<QLineEdit *>(proxy->widget());
    if (commit && editor && m_controller && !m_editingLocked) {
        if (dynamic_cast<const Comment *>(m_controller->document().find(m_inlineEditId))) {
            m_controller->setCommentContent(m_inlineEditId, editor->text());
        } else if (!m_controller->renameElement(m_inlineEditId, editor->text())) {
            editor->setToolTip(tr("The name cannot be empty or duplicate another variable."));
            QToolTip::showText(editor->mapToGlobal(QPoint(0, editor->height())), editor->toolTip(), editor);
            editor->setFocus(Qt::OtherFocusReason);
            editor->selectAll();
            return;
        }
    }
    m_inlineEditor.clear();
    m_inlineEditId = 0;
    if (editor)
        editor->blockSignals(true);
    removeItem(proxy);
    proxy->deleteLater();
}

void DiagramScene::updateAutomaticRoute(RoutedItem *item)
{
    if (!m_controller || !item || item->type() != ArrowItem::Type || !item->from() || !item->to())
        return;
    const Route route = m_controller->document().view(m_controller->activeViewId()).route(item->id());
    if (route.manual || route.locked || route.mode != RouteMode::Orthogonal)
        return;
    item->setAutomaticRoute(m_router.route(item->from()->center(), item->to()->center(), item->from()->id(), item->to()->id(), m_obstacles));
}

void DiagramScene::rerouteAll()
{
    if (m_editingLocked)
        return;
    for (DiagramItem *item : m_items) {
        if (auto *routed = dynamic_cast<RoutedItem *>(item))
            updateAutomaticRoute(routed);
    }
}

void DiagramScene::toggleSelectedRouteLock()
{
    if (!m_controller || m_editingLocked)
        return;
    for (QGraphicsItem *item : selectedItems()) {
        if (auto *routed = dynamic_cast<RoutedItem *>(item)) {
            if (!m_controller->canEditFromCanvas(routed->id()))
                continue;
            Route route = m_controller->document().view(m_controller->activeViewId()).route(routed->id());
            route.locked = !route.locked;
            m_controller->setRoute(routed->id(), route);
        }
    }
}

void DiagramScene::updateSceneRect()
{
    QRectF bounds = documentItemsBoundingRect().adjusted(-1000.0, -1000.0, 1000.0, 1000.0);
    if (bounds.isEmpty())
        bounds = QRectF(-1000.0, -1000.0, 2000.0, 2000.0);
    setSceneRect(bounds);
}

void DiagramScene::finishMove(EntityId id, const QPointF &position, Qt::KeyboardModifiers modifiers)
{
    if (!m_controller || m_editingLocked || !m_controller->canEditFromCanvas(id))
        return;
    const QList<QGraphicsItem *> selection = selectedItems();
    if (modifiers & Qt::ControlModifier) {
        const Vec2 origin = m_controller->document().view(m_controller->activeViewId()).position(id);
        const QPointF anchor = m_copyGhosts.value(id) ? m_copyGhosts.value(id)->pos() : position;
        const QPointF offset = snapPoint(anchor) - QPointF(origin.x, origin.y);
        if (offset.isNull())
            return;
        QVector<EntityId> ids;
        for (auto it = m_dragOrigins.constBegin(); it != m_dragOrigins.constEnd(); ++it)
            ids.push_back(it.key());
        if (ids.isEmpty())
            return;
        const ClipboardData clipboard = m_controller->copyElements(ids);
        const QVector<EntityId> copies = m_controller->pasteClipboard(clipboard, offset);
        for (EntityId original : ids) {
            DiagramItem *item = m_items.value(original);
            const Vec2 originalPosition = m_controller->document().view(m_controller->activeViewId()).position(original);
            if (item)
                item->setPos(QPointF(originalPosition.x, originalPosition.y));
        }
        clearSelection();
        for (EntityId copy : copies) {
            if (DiagramItem *item = m_items.value(copy))
                item->setSelected(true);
        }
        return;
    }

    QVector<std::pair<EntityId, QPointF>> positions;
    for (QGraphicsItem *item : selection) {
        auto *diagramItem = dynamic_cast<DiagramItem *>(item);
        if (diagramItem && (diagramItem->flags() & QGraphicsItem::ItemIsMovable))
            positions.push_back({diagramItem->id(), snapPoint(diagramItem->pos())});
    }
    m_controller->moveElements(positions);
}

void DiagramScene::drawBackground(QPainter *painter, const QRectF &rect)
{
    painter->fillRect(rect, diagram_palette::CanvasBackgroundColor);
    if (!m_gridVisible)
        return;
    painter->setPen(QPen(diagram_palette::GridColor, 0.0));
    const double left = qFloor(rect.left() / m_gridSize) * m_gridSize;
    const double top = qFloor(rect.top() / m_gridSize) * m_gridSize;
    for (double x = left; x < rect.right(); x += m_gridSize)
        painter->drawLine(QPointF(x, rect.top()), QPointF(x, rect.bottom()));
    for (double y = top; y < rect.bottom(); y += m_gridSize)
        painter->drawLine(QPointF(rect.left(), y), QPointF(rect.right(), y));
}
