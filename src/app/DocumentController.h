#pragma once

#include <core/ChangeSet.h>
#include <core/simulation/EditEffects.h>
#include "ProjectionAdditionPlan.h"
#include <core/Document.h>

#include <QObject>
#include <QPointF>
#include <QSet>
#include <QUndoStack>

#include <optional>
#include <QVector>

struct ClipboardData {
    QVector<qds::core::ElementSnapshot> elements;
    QVector<qds::core::ElementViewSnapshot> projections;

    bool empty() const { return elements.empty(); }
};

class QFont;

class DocumentController : public QObject
{
    Q_OBJECT

public:
    explicit DocumentController(QObject *parent = nullptr);

    const qds::core::Document &document() const;
    quint64 definitionRevision() const { return m_definitionRevision; }
    quint64 planRevision() const { return m_planRevision; }
    QUndoStack &undoStack();

    qds::core::ViewId activeViewId() const { return m_activeViewId; }
    bool setActiveViewId(qds::core::ViewId id);
    qds::core::ViewId createView(const QString &name = {});
    qds::core::ViewId duplicateView(qds::core::ViewId id);
    bool renameView(qds::core::ViewId id, const QString &name);
    bool moveView(qds::core::ViewId id, int newIndex);
    bool deleteView(qds::core::ViewId id);

    qds::core::EntityId createVariable(qds::core::ElementKind kind, const QPointF &position);
    qds::core::EntityId createLookup(const QPointF &position);
    qds::core::EntityId createFlow(qds::core::EntityId from, qds::core::EntityId to);
    qds::core::EntityId createFlow(
        qds::core::EntityId from,
        qds::core::EntityId to,
        std::optional<QPointF> fromPosition,
        std::optional<QPointF> toPosition);
    qds::core::EntityId createConnector(qds::core::EntityId from, qds::core::EntityId to,
        qds::core::ConnectorPolarity polarity = qds::core::ConnectorPolarity::None);
    qds::core::EntityId createCloud(const QPointF &position);
    qds::core::EntityId createComment(const QString &text, const QPointF &position);
    qds::core::EntityId createLoopIdentifier(qds::core::LoopKind kind, qds::core::LoopDirection direction,
        const QString &name, const QPointF &position);
    qds::core::EntityId createChart(const qds::core::ChartDefinition::Data &data, const QPointF &position);
    bool setChart(qds::core::EntityId id, const qds::core::ChartDefinition::Data &data);
    bool resizeChart(qds::core::EntityId id, const qds::core::ChartDefinition::Data &data, const QPointF &position);
    qds::core::EntityId copyChartToLayer(qds::core::EntityId id, qds::core::LayerId layerId);
    qds::core::EntityId createSliderGroup(const qds::core::SliderGroupDefinition::Data &data, const QPointF &position);
    bool setSliderGroup(qds::core::EntityId id, const qds::core::SliderGroupDefinition::Data &data);
    bool resizeSliderGroup(qds::core::EntityId id, const qds::core::SliderGroupDefinition::Data &data,
        const QPointF &position);
    qds::core::EntityId copySliderGroupToLayer(qds::core::EntityId id, qds::core::LayerId layerId);
    void removeElements(const QVector<qds::core::EntityId> &ids);
    bool renameElement(qds::core::EntityId id, const QString &name);
    void setEquation(qds::core::EntityId id, const QString &equation);
    bool setModelParameterValue(qds::core::EntityId id, double value);
    std::optional<int> applyModelParameterValues(const QVector<QPair<qds::core::EntityId, double>> &values,
        const QVector<QPair<qds::core::EntityId, QString>> &choices = {});
    void setInitialEquation(qds::core::EntityId id, const QString &equation);
    void setUnit(qds::core::EntityId id, const QString &unit);
    void setComment(qds::core::EntityId id, const QString &comment);
    void setCommentContent(qds::core::EntityId id, const QString &content);
    bool setLoopIdentifier(qds::core::EntityId id, qds::core::LoopKind kind,
        qds::core::LoopDirection direction, const QString &name);
    bool setLookup(qds::core::EntityId id, const std::optional<qds::core::LookupDefinition> &lookup);
    bool setLookupAlternatives(qds::core::EntityId id, const qds::core::LookupAlternatives &alternatives);
    bool setModelParameterChoice(qds::core::EntityId id, const QString &choiceKey);
    bool setDataDefinition(qds::core::EntityId id, const QString &equation,
        qds::core::DataInterpolationMode mode, const qds::core::DataSeries &series);
    bool applyDefinition(const qds::core::ElementSnapshot &data);
    bool defineMacro(const qds::core::MacroDefinitionData &macro);
    bool setMacro(const qds::core::MacroSignature &signature, const qds::core::MacroDefinitionData &macro);
    bool removeMacro(const qds::core::MacroSignature &signature);
    bool defineAssertion(const qds::core::ConditionalAssertionData &assertion);
    bool setAssertion(const QString &nameKey, const qds::core::ConditionalAssertionData &assertion);
    bool removeAssertion(const QString &nameKey);
    bool setParameterRange(qds::core::EntityId id, const std::optional<qds::core::SimulationRange> &range);
    bool setModelParameter(qds::core::EntityId id, bool parameter);
    bool setSimulationSettings(const qds::core::SimulationSettings &settings);
    bool setInteractiveSimulationSettings(const qds::core::InteractiveSimulationSettings &settings);
    bool setMonteCarloSettings(const qds::core::MonteCarloSettings &settings);
    bool setNoiseSeed(std::optional<quint32> seed);
    void setFontStyle(qds::core::EntityId id, const QFont &font);
    void moveElements(const QVector<std::pair<qds::core::EntityId, QPointF>> &positions);
    bool reconnectFlow(qds::core::EntityId id, qds::core::EntityId from, qds::core::EntityId to);
    bool reconnectConnector(qds::core::EntityId id, qds::core::EntityId from, qds::core::EntityId to);
    bool setConnectorAnnotations(qds::core::EntityId id, qds::core::ConnectorPolarity polarity, bool delayMark);
    void setRoute(qds::core::EntityId id, const qds::core::Route &route);
    qds::core::LayerId activeLayerId() const;
    bool setActiveLayerId(qds::core::LayerId id);
    bool canCreateInActiveLayer() const;
    bool canEditFromCanvas(qds::core::EntityId id) const;
    qds::core::LayerId createLayer(const QString &name = {});
    bool renameLayer(qds::core::LayerId id, const QString &name);
    bool setLayerState(qds::core::LayerId id, bool visible, bool selectable, bool locked);
    bool moveLayer(qds::core::LayerId id, int newIndex);
    bool reorderLayers(const QVector<qds::core::LayerId> &orderedIds);
    bool deleteLayer(qds::core::LayerId id, qds::core::LayerDeletionMode mode);
    void setElementsLayer(const QVector<qds::core::EntityId> &ids, qds::core::LayerId layerId);
    void removeProjections(const QVector<qds::core::EntityId> &ids);
    bool addProjection(qds::core::EntityId id, const QPointF &position);
    bool showFlowInCurrentView(qds::core::EntityId id, const QPointF &center);
    ProjectionAdditionPlan addToViewPlan(qds::core::ViewId targetViewId,
        const QVector<qds::core::EntityId> &ids) const;
    bool addElementsToView(qds::core::ViewId targetViewId, const QVector<qds::core::EntityId> &ids,
        bool cloudConfirmed = false);
    bool canAssociateNewElement(qds::core::EntityId id, const QString &name) const;
    bool associateNewElement(qds::core::EntityId id, const QString &name);
    void replaceDocument(qds::core::Document document);
    ClipboardData copyElements(const QVector<qds::core::EntityId> &ids) const;
    QVector<qds::core::EntityId> pasteClipboard(const ClipboardData &clipboard, const QPointF &offset);

signals:
    void documentChanged(const qds::core::ChangeNotification &notification);
    void activeViewChanged(qds::core::ViewId id);
    void viewDuplicated(qds::core::ViewId source, qds::core::ViewId copy);

private:
    qds::core::EntityId copyViewElementToLayer(qds::core::EntityId id, qds::core::LayerId layerId);
    void rollbackCreated(const QVector<qds::core::EntityId> &created);
    bool assignActiveLayer(qds::core::EntityId id);
    void appendProjectionRemoval(const QVector<qds::core::EntityId> &ids, qds::core::ChangeSet &changes);
    void appendCreatedFlowConnectors(qds::core::ViewId viewId, qds::core::LayerId layerId,
        const QVector<qds::core::EntityId> &ids, qds::core::ChangeSet &changes);
    bool appendCopiedProjection(qds::core::ViewId sourceViewId, qds::core::ViewId targetViewId,
        qds::core::LayerId targetLayerId, qds::core::EntityId id, qds::core::ChangeSet &changes,
        QVector<qds::core::EntityId> &added);
    qds::core::EntityId appendCopiedPrivateElement(qds::core::ViewId sourceViewId, qds::core::ViewId targetViewId,
        qds::core::LayerId targetLayerId, qds::core::EntityId id, qds::core::ChangeSet &changes,
        const QPointF &offset = QPointF());
    bool appendAddedProjection(qds::core::EntityId id, const QPointF &position,
        qds::core::ChangeSet &changes, QVector<qds::core::EntityId> &added);
    void appendLayerRecord(qds::core::LayerId id, const qds::core::LayerData &before, int beforeIndex,
        qds::core::ChangeSet &changes);
    void pushChanges(const qds::core::ChangeSet &changes, bool alreadyApplied = false);
    void applyChanges(const qds::core::ChangeSet &changes, bool after);
    void applyRecord(const qds::core::ElementChangeRecord &record, bool after,
        qds::core::ChangeNotification &notification);
    void applyProjectionRecord(const qds::core::ElementViewChangeRecord &record, bool after,
        bool preserveDefinition, qds::core::ChangeNotification &notification);
    void applyLayerRecord(const qds::core::LayerChangeRecord &record, bool after,
        qds::core::ChangeNotification &notification);
    void applyViewRecord(const qds::core::ViewChangeRecord &record, bool after,
        qds::core::ChangeNotification &notification);
    void applyModelChangeEffects(const qds::core::ChangeSet &changes,
        qds::core::ChangeNotification &notification);
    void applyModelChangeEffects(const qds::core::SimulationEditEffects &effects,
        qds::core::ChangeNotification &notification);
    void notifyDefinitionChange();
    void notify(const qds::core::ChangeNotification &notification);

    qds::core::Document m_document;
    QUndoStack m_undoStack;
    QSet<qds::core::EntityId> m_newPlaceholders;
    qds::core::ViewId m_activeViewId = qds::core::kDefaultViewId;
    QHash<qds::core::ViewId, qds::core::LayerId> m_activeLayerIds;
    quint64 m_definitionRevision = 0;
    quint64 m_planRevision = 0;
};
