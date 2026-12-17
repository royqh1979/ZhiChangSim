#pragma once

#include "DiagramItems.h"
#include "Routing.h"
#include "SceneLayer.h"

#include <core/ChangeSet.h>
#include <core/Document.h>
#include <core/LoopAnalysis.h>

#include <QElapsedTimer>
#include <QGraphicsScene>
#include <QHash>
#include <QPointer>
#include <QSet>

class DocumentController;
class QGraphicsLineItem;
class QGraphicsProxyWidget;
class QImage;
class QMenu;
class ModelParameterControl;
class QLineEdit;

class DiagramScene : public QGraphicsScene
{
    Q_OBJECT

public:
    enum class Tool {
        Select,
        AddStock,
        AddVariable,
        AddCloud,
        AddComment,
        AddLoop,
        AddChart,
        AddSliderGroup,
        AddFlow,
        Connect
    };

    explicit DiagramScene(DocumentController *controller, QObject *parent = nullptr);
    ~DiagramScene() override;

    void setTool(Tool tool);
    Tool tool() const;
    void setLoopCreationKind(qds::core::LoopKind kind);
    qds::core::LoopKind loopCreationKind() const { return m_loopCreationKind; }
    void setCreationPolarity(qds::core::ConnectorPolarity polarity) { m_creationPolarity = polarity; }
    qds::core::ConnectorPolarity creationPolarity() const { return m_creationPolarity; }
    void setEditingLocked(bool locked);
    bool editingLocked() const { return m_editingLocked; }
    void hideCreationPreview();
    bool spacePressed() const { return m_spacePressed; }
    void clearSpacePressed() { m_spacePressed = false; }
    qds::core::EntityId createElementAt(qds::core::ElementKind kind, const QPointF &position);
    void rebuildActiveView();
    void setInteractiveSimulationValues(bool active, const QHash<qds::core::EntityId, double> &values,
        const QSet<qds::core::EntityId> &heldIds = {});

signals:
    void editingFinished();
    void formulaEditorRequested(qds::core::EntityId id);
    void displayPropertiesRequested(qds::core::EntityId id);
    void editingLockRequested(bool locked);
    void operationRejected(const QString &message);
    void interactiveValueEdited(qds::core::EntityId id, double value);
    void interactiveHoldChanged(qds::core::EntityId id, bool held);

public:
    void removeSelected();
    bool addSelectedToView(qds::core::ViewId targetViewId);
    void deleteSelectedFromModel();
    bool renameSelected(const QString &newName);
    bool setSelectedEquation(const QString &equation);
    const qds::core::ModelElement *selectedModelElement() const;
    const qds::core::Comment *selectedComment() const;
    bool isDirectEditTextAt(const QPointF &scenePos) const;
    QVector<qds::core::EntityId> selectedElementIds() const;
    QVector<qds::core::EntityId> findElements(const QString &text) const;
    void selectAllItems();
    void alignSelected(Qt::Alignment alignment);
    void distributeSelected(bool horizontal);
    void setGridVisible(bool visible);
    bool gridVisible() const { return m_gridVisible; }
    int sceneLayerCount() const { return m_sceneLayers.size(); }
    int assistLayerItemCount() const { return m_linkHighlights.size(); }
    QRectF documentItemsBoundingRect() const;
    QRectF contentRect(bool selectionOnly = false) const;
    QImage renderImage(bool selectionOnly = false);
    void setSnapEnabled(bool enabled);
    void refreshAppearance();
    void setSelectedRouteMode(qds::core::RouteMode mode);
    void resetSelectedRoute();
    void rerouteAll();
    void toggleSelectedRouteLock();
    QPointF snapPoint(const QPointF &position) const;
    DiagramItem *item(qds::core::EntityId id) const;
    QString highlightCausalLinks(const QVector<qds::core::LoopLink> &links);
    void clearLinkHighlights();
    int linkHighlightCount() const { return m_linkHighlights.size(); }
    bool selectLoop(const qds::core::ModelLoop &loop, QString *message);
    bool selectLoopLink(const qds::core::LoopLink &link, QString *message);
    bool canSelectLoopLink(const qds::core::LoopLink &link) const;

protected:
    bool eventFilter(QObject *watched, QEvent *event) override;
    void keyPressEvent(QKeyEvent *event) override;
    void keyReleaseEvent(QKeyEvent *event) override;
    void mousePressEvent(QGraphicsSceneMouseEvent *event) override;
    void mouseMoveEvent(QGraphicsSceneMouseEvent *event) override;
    void mouseReleaseEvent(QGraphicsSceneMouseEvent *event) override;
    void mouseDoubleClickEvent(QGraphicsSceneMouseEvent *event) override;
    void contextMenuEvent(QGraphicsSceneContextMenuEvent *event) override;
    void drawBackground(QPainter *painter, const QRectF &rect) override;

private:
    enum class DirectEditKind { None, Name, Value };

    struct DirectEditTarget {
        DiagramItem *item = nullptr;
        DirectEditKind kind = DirectEditKind::None;
    };

    DirectEditTarget directEditTargetAt(const QPointF &scenePos) const;
    void applyChangeNotification(const qds::core::ChangeNotification &notification);
    void refreshVisibility();
    bool elementVisible(qds::core::EntityId id) const;
    bool elementSelectable(qds::core::EntityId id) const;
    void syncSceneLayers();
    void pruneSceneLayers();
    void assignItemLayer(DiagramItem *item);
    DiagramItem *createCanvasItem(qds::core::EntityId id);
    void createCanvasItems(QVector<qds::core::EntityId> ids);
    RoutedItem *selectedRoutedItem() const;
    void updateDependentRoutes(qds::core::EntityId id);
    void updateSceneRect();
    void finishMove(qds::core::EntityId id, const QPointF &position, Qt::KeyboardModifiers modifiers);
    void createCopyGhosts();
    void clearCopyGhosts();
    void syncControlPoints();
    void syncChartResizeHandles();
    void updateControlHandle(int handleIndex, qds::core::EntityId id, int pointIndex,
        ControlPointHandle::Role role, const QPointF &position);
    void previewControlPoint(qds::core::EntityId id, int index, const QPointF &position);
    void repositionPeerHandles(RoutedItem *item, int draggedIndex, ControlPointHandle::Role draggedRole);
    void finishControlPoint(qds::core::EntityId id, int index, const QPointF &position);
    void removeControlPoint(qds::core::EntityId id, int index);
    void updateAutomaticRoute(RoutedItem *item);
    void setEndpointTarget(DiagramItem *target);
    void beginInlineEdit(DiagramItem *item);
    void finishInlineEdit(bool commit);
    void cancelRubberLine();
    void finishConnection(const QPointF &scenePos);
    void cancelEndpointPreview();
    void createCreationPreview();
    void updateCreationPreview(const QPointF &position);
    void clearCreationPreview();
    void addEditingLockAction(QMenu &menu);
    void syncParameterEditor();
    void updateItemSimulationValue(DiagramItem *item);
    void beginInteractiveValueEdit(DiagramItem *item);
    void finishInteractiveValueEdit(bool commit);
    DiagramItem *realLinkItem(const qds::core::LoopLink &link) const;
    void addLinkHighlight(const QPainterPath &path, bool projected);

    QPointer<DocumentController> m_controller;
    QHash<qds::core::EntityId, DiagramItem *> m_items;
    Tool m_tool = Tool::Select;
    qds::core::LoopKind m_loopCreationKind = qds::core::LoopKind::Generic;
    qds::core::ConnectorPolarity m_creationPolarity = qds::core::ConnectorPolarity::None;
    qds::core::EntityId m_connectionSource = 0;
    QPointF m_connectionStart;
    QGraphicsLineItem *m_rubberLine = nullptr;
    QPointer<DiagramItem> m_creationPreview;
    QPointer<RoutedItem> m_endpointPreviewItem;
    QPointer<DiagramItem> m_endpointTarget;
    QPointer<QGraphicsProxyWidget> m_inlineEditor;
    QPointer<QGraphicsProxyWidget> m_parameterEditor;
    QPointer<ModelParameterControl> m_parameterControl;
    QHash<qds::core::EntityId, double> m_simulationValues;
    QSet<qds::core::EntityId> m_simulationHeldIds;
    bool m_simulationValuesActive = false;
    QPointer<QGraphicsProxyWidget> m_interactiveValueEditor;
    QPointer<QLineEdit> m_interactiveLineEdit;
    qds::core::EntityId m_interactiveValueEditId = 0;
    bool m_interactiveValueReturnPressed = false;
    qds::core::EntityId m_inlineEditId = 0;
    QList<ControlPointHandle *> m_controlHandles;
    ObstacleIndex m_obstacles;
    OrthogonalRouter m_router;
    bool m_gridVisible = true;
    QHash<qds::core::LayerId, ::SceneLayer *> m_sceneLayers;
    ::SceneLayer *m_assistLayer = nullptr;
    bool m_snapEnabled = true;
    bool m_spacePressed = false;
    bool m_editingLocked = false;
    bool m_areaSelecting = false;
    bool m_variableDragging = false;
    bool m_bulkClear = false;
    QPointF m_dragStart;
    QPoint m_pressScreenPos;
    QElapsedTimer m_pressTimer;
    qds::core::EntityId m_pressEditId = 0;
    DirectEditKind m_pressEditKind = DirectEditKind::None;
    QPointer<DiagramItem> m_dragCursorItem;
    QHash<qds::core::EntityId, QPointF> m_dragOrigins;
    QHash<qds::core::EntityId, QPointer<DiagramItem>> m_copyGhosts;
    QList<QGraphicsItem *> m_linkHighlights;
    bool m_copyDragDriven = false;
    double m_gridSize = 20.0;
};
