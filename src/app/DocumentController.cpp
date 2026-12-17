#include "DocumentController.h"

#include <QFont>
#include <QUndoCommand>
#include <core/Identifier.h>

#include <algorithm>
#include <cmath>
#include <functional>
#include <unordered_map>
#include <unordered_set>

using namespace qds::core;

namespace {

class ChangeCommand : public QUndoCommand
{
public:
    using Apply = std::function<void(const ChangeSet &, bool)>;

    ChangeCommand(const Apply &apply, const ChangeSet &changes, bool alreadyApplied)
        : m_apply(apply)
        , m_changes(changes)
        , m_alreadyApplied(alreadyApplied)
    {
    }

    void undo() override;
    void redo() override;

private:
    Apply m_apply;
    ChangeSet m_changes;
    bool m_alreadyApplied;
    bool m_firstRedo = true;
};

class SimulationSettingsCommand : public QUndoCommand
{
public:
    using Apply = std::function<void(const SimulationSettings &)>;

    SimulationSettingsCommand(const Apply &apply, const SimulationSettings &before, const SimulationSettings &after)
        : m_apply(apply)
        , m_before(before)
        , m_after(after)
    {
    }

    void undo() override { m_apply(m_before); }
    void redo() override { m_apply(m_after); }

private:
    Apply m_apply;
    SimulationSettings m_before;
    SimulationSettings m_after;
};

class InteractiveSimulationSettingsCommand : public QUndoCommand
{
public:
    using Apply = std::function<void(const InteractiveSimulationSettings &)>;

    InteractiveSimulationSettingsCommand(const Apply &apply, const InteractiveSimulationSettings &before,
        const InteractiveSimulationSettings &after)
        : m_apply(apply)
        , m_before(before)
        , m_after(after)
    {
    }

    void undo() override { m_apply(m_before); }
    void redo() override { m_apply(m_after); }

private:
    Apply m_apply;
    InteractiveSimulationSettings m_before;
    InteractiveSimulationSettings m_after;
};

class MonteCarloSettingsCommand : public QUndoCommand
{
public:
    using Apply = std::function<void(const MonteCarloSettings &)>;

    MonteCarloSettingsCommand(const Apply &apply, const MonteCarloSettings &before, const MonteCarloSettings &after)
        : m_apply(apply)
        , m_before(before)
        , m_after(after)
    {
    }

    void undo() override { m_apply(m_before); }
    void redo() override { m_apply(m_after); }

private:
    Apply m_apply;
    MonteCarloSettings m_before;
    MonteCarloSettings m_after;
};

class DocumentCommand : public QUndoCommand
{
public:
    using Apply = std::function<void(bool)>;

    DocumentCommand(const Apply &apply, bool alreadyApplied)
        : m_apply(apply)
        , m_alreadyApplied(alreadyApplied)
    {
    }

    void undo() override { m_apply(false); }
    void redo() override
    {
        if (m_alreadyApplied && m_firstRedo) {
            m_firstRedo = false;
            return;
        }
        m_firstRedo = false;
        m_apply(true);
    }

private:
    Apply m_apply;
    bool m_alreadyApplied;
    bool m_firstRedo = true;
};

bool hasView(const Document &document, ViewId id)
{
    for (const ViewDefinition *view : document.views()) {
        if (view->id() == id)
            return true;
    }
    return false;
}

int viewIndex(const Document &document, ViewId id)
{
    const QVector<const ViewDefinition *> views = document.views();
    for (int index = 0; index < views.size(); ++index) {
        if (views[index]->id() == id)
            return index;
    }
    return -1;
}

LayerChangeRecord layerSnapshot(const Document &document, ViewId viewId, LayerId id)
{
    LayerChangeRecord record;
    record.viewId = viewId;
    record.id = id;
    const ViewDefinition &view = document.view(viewId);
    record.beforeIndex = view.layerIndex(id);
    if (const LayerData *layer = view.findLayer(id))
        record.before = *layer;
    return record;
}

void appendAddedRecord(const Document &document, ViewId viewId, EntityId id, ChangeSet &changes)
{
    ElementChangeRecord semantic;
    semantic.id = id;
    semantic.kind = document.find(id)->kind();
    semantic.after = document.capture(id);
    changes.records.push_back(std::move(semantic));

    ElementViewChangeRecord projection;
    projection.viewId = viewId;
    projection.id = id;
    projection.after = document.captureProjection(viewId, id);
    changes.projectionRecords.push_back(std::move(projection));
}

ElementChangeRecord removedRecord(const Document &document, EntityId id)
{
    ElementChangeRecord record;
    record.id = id;
    record.kind = document.find(id)->kind();
    record.before = document.capture(id);
    return record;
}

QHash<EntityId, ElementSnapshot> loopSnapshots(const Document &document)
{
    QHash<EntityId, ElementSnapshot> snapshots;
    for (const DocumentElement &element : document.elements()) {
        if (element.kind() == ElementKind::LoopIdentifier)
            snapshots.insert(element.id(), *document.capture(element.id()));
    }
    return snapshots;
}

void appendLoopUpdates(const Document &document, const QHash<EntityId, ElementSnapshot> &before, ChangeSet &changes)
{
    for (auto it = before.constBegin(); it != before.constEnd(); ++it) {
        const std::optional<ElementSnapshot> after = document.capture(it.key());
        if (!after || *after == it.value())
            continue;
        ElementChangeRecord record;
        record.id = it.key();
        record.kind = ElementKind::LoopIdentifier;
        record.before = it.value();
        record.after = *after;
        changes.records.push_back(std::move(record));
    }
}

QHash<EntityId, ElementSnapshot> sliderGroupSnapshots(const Document &document)
{
    QHash<EntityId, ElementSnapshot> snapshots;
    for (const DocumentElement &element : document.elements()) {
        if (element.kind() == ElementKind::SliderGroup)
            snapshots.insert(element.id(), *document.capture(element.id()));
    }
    return snapshots;
}

void prependSliderGroupUpdates(const Document &document, const QHash<EntityId, ElementSnapshot> &before,
    ChangeSet &changes)
{
    for (auto it = before.constBegin(); it != before.constEnd(); ++it) {
        const std::optional<ElementSnapshot> after = document.capture(it.key());
        if (!after || *after == it.value())
            continue;
        ElementChangeRecord record;
        record.id = it.key();
        record.kind = ElementKind::SliderGroup;
        record.before = it.value();
        record.after = *after;
        changes.records.prepend(std::move(record));
    }
}

double flowBoundaryMinimum(const ElementSnapshot &data)
{
    return data.boundaryCheck ? data.boundaryCheck->minimum : 0.0;
}

bool diagramChanged(const ElementSnapshot &before, const ElementSnapshot &after)
{
    return before.kind != after.kind || before.displayName != after.displayName
        || before.content != after.content || before.flowEndpoints != after.flowEndpoints
        || (after.kind == ElementKind::Flow
            && flowBoundaryMinimum(before) != flowBoundaryMinimum(after))
        || (before.equation != after.equation
            && (scalarLiteralTargetKind(before) || scalarLiteralTargetKind(after)))
        || (before.initialEquation != after.initialEquation
            && (scalarLiteralTargetKind(before) || scalarLiteralTargetKind(after)))
        || before.modelParameter != after.modelParameter || before.lookupAlternatives != after.lookupAlternatives
        || before.loopKind != after.loopKind || before.loopDirection != after.loopDirection
        || before.loopName != after.loopName || before.loopSerial != after.loopSerial
        || !(before.chartData == after.chartData) || !(before.sliderGroupData == after.sliderGroupData)
        || before.polarity != after.polarity || before.delayMark != after.delayMark
        || before.from != after.from || before.to != after.to;
}

void appendUnique(QVector<EntityId> &ids, EntityId id)
{
    if (!ids.contains(id))
        ids.push_back(id);
}

void appendSemanticNotification(const ElementChangeRecord &record, ViewId activeViewId,
    const Document &document, ChangeNotification &notification)
{
    if (!record.before || !record.after)
        return;
    appendUnique(notification.updated, record.id);
    if (diagramChanged(*record.before, *record.after) && document.view(activeViewId).isProjected(record.id))
        appendUnique(notification.diagramUpdated, record.id);
}

void appendProjectionNotification(const ElementViewChangeRecord &record, ViewId activeViewId,
    ChangeNotification &notification)
{
    if (record.viewId != activeViewId)
        return;
    if (!record.after)
        appendUnique(notification.removed, record.id);
    else if (!record.before)
        appendUnique(notification.added, record.id);
    else if (*record.before != *record.after)
        appendUnique(notification.diagramUpdated, record.id);
}

int removalRank(ElementKind kind)
{
    if (kind == ElementKind::Connector)
        return 0;
    if (kind == ElementKind::Flow)
        return 1;
    return 2;
}

QPointF point(Vec2 value)
{
    return QPointF(value.x, value.y);
}

Vec2 vec(const QPointF &value)
{
    return {value.x(), value.y()};
}

QString uniqueCopyName(const Document &document, const QString &base)
{
    if (!document.findByName(base))
        return base;
    for (int suffix = 2;; ++suffix) {
        const QString candidate = base + " " + QString::number(suffix);
        if (!document.findByName(candidate))
            return candidate;
    }
}

void addModelChangeEffects(SimulationEditEffects &target, const SimulationEditEffects &source)
{
    target.definitionChanged = target.definitionChanged || source.definitionChanged;
    target.planChanged = target.planChanged || source.planChanged;
    target.evaluationRequired = target.evaluationRequired || source.evaluationRequired;
}

bool commandCreatesElement(const ChangeSet &changes, EntityId id)
{
    for (const ElementChangeRecord &record : changes.records) {
        if (record.id == id && !record.before && record.after)
            return true;
    }
    return false;
}

} // namespace

void ChangeCommand::undo()
{
    m_apply(m_changes, false);
}

void ChangeCommand::redo()
{
    if (m_alreadyApplied && m_firstRedo) {
        m_firstRedo = false;
        return;
    }
    m_firstRedo = false;
    m_apply(m_changes, true);
}

DocumentController::DocumentController(QObject *parent)
    : QObject(parent)
{
    qRegisterMetaType<ViewId>("qds::core::ViewId");
    m_activeLayerIds.insert(m_activeViewId, m_document.view(m_activeViewId).defaultLayerId());
}

const Document &DocumentController::document() const
{
    return m_document;
}

QUndoStack &DocumentController::undoStack()
{
    return m_undoStack;
}

bool DocumentController::setActiveViewId(ViewId id)
{
    if (!hasView(m_document, id))
        return false;
    if (m_activeViewId == id)
        return true;
    m_activeViewId = id;
    if (!m_activeLayerIds.contains(id))
        m_activeLayerIds.insert(id, m_document.view(id).defaultLayerId());
    emit activeViewChanged(id);
    return true;
}

ViewId DocumentController::createView(const QString &name)
{
    const ViewId id = m_document.createView(name);
    if (id == 0)
        return 0;
    ViewChangeRecord record;
    record.id = id;
    record.after = m_document.captureView(id);
    record.beforeIndex = -1;
    record.afterIndex = viewIndex(m_document, id);
    m_activeLayerIds.insert(id, m_document.view(id).defaultLayerId());
    setActiveViewId(id);
    pushChanges(ChangeSet {{}, {}, {}, {record}}, true);
    return id;
}

ViewId DocumentController::duplicateView(ViewId id)
{
    const ViewId copy = m_document.duplicateView(id);
    if (copy == 0)
        return 0;
    ViewChangeRecord record;
    record.id = copy;
    record.after = m_document.captureView(copy);
    record.beforeIndex = -1;
    record.afterIndex = viewIndex(m_document, copy);
    m_activeLayerIds.insert(copy, m_document.view(copy).defaultLayerId());
    emit viewDuplicated(id, copy);
    setActiveViewId(copy);
    pushChanges(ChangeSet {{}, {}, {}, {record}}, true);
    return copy;
}

bool DocumentController::renameView(ViewId id, const QString &name)
{
    if (!hasView(m_document, id))
        return false;
    ViewChangeRecord record;
    record.id = id;
    record.before = m_document.captureView(id);
    record.beforeIndex = viewIndex(m_document, id);
    if (!m_document.renameView(id, name))
        return false;
    record.after = m_document.captureView(id);
    record.afterIndex = record.beforeIndex;
    if (record.before->name == record.after->name)
        return true;
    pushChanges(ChangeSet {{}, {}, {}, {record}}, true);
    return true;
}

bool DocumentController::moveView(ViewId id, int newIndex)
{
    if (!hasView(m_document, id))
        return false;
    ViewChangeRecord record;
    record.id = id;
    record.before = m_document.captureView(id);
    record.beforeIndex = viewIndex(m_document, id);
    if (!m_document.moveView(id, newIndex))
        return false;
    record.after = m_document.captureView(id);
    record.afterIndex = viewIndex(m_document, id);
    pushChanges(ChangeSet {{}, {}, {}, {record}}, true);
    return true;
}

bool DocumentController::deleteView(ViewId id)
{
    if (!hasView(m_document, id) || m_document.views().size() <= 1)
        return false;
    ViewChangeRecord record;
    record.id = id;
    record.before = m_document.captureView(id);
    record.beforeIndex = viewIndex(m_document, id);
    record.afterIndex = -1;
    const QVector<const ViewDefinition *> views = m_document.views();
    ViewId replacement = 0;
    if (m_activeViewId == id) {
        const int replacementIndex = record.beforeIndex + 1 < views.size()
            ? record.beforeIndex + 1 : record.beforeIndex - 1;
        replacement = views[replacementIndex]->id();
    }
    if (!m_document.removeView(id))
        return false;
    m_activeLayerIds.remove(id);
    if (replacement != 0)
        setActiveViewId(replacement);
    pushChanges(ChangeSet {{}, {}, {}, {record}}, true);
    return true;
}

bool DocumentController::assignActiveLayer(EntityId id)
{
    return id != 0 && m_document.setElementLayer(m_activeViewId, id, activeLayerId());
}

EntityId DocumentController::createVariable(ElementKind kind, const QPointF &position)
{
    if (!canCreateInActiveLayer())
        return 0;
    const EntityId id = m_document.createVariable(m_activeViewId, kind, vec(position));
    if (id != 0 && assignActiveLayer(id)) {
        m_newPlaceholders.insert(id);
        ChangeSet changes;
        appendAddedRecord(m_document, m_activeViewId, id, changes);
        pushChanges(changes, true);
        return id;
    }
    return 0;
}

EntityId DocumentController::createLookup(const QPointF &position)
{
    if (!canCreateInActiveLayer())
        return 0;
    const EntityId id = m_document.createLookup(m_activeViewId, vec(position));
    if (id != 0 && assignActiveLayer(id)) {
        m_newPlaceholders.insert(id);
        ChangeSet changes;
        appendAddedRecord(m_document, m_activeViewId, id, changes);
        pushChanges(changes, true);
        return id;
    }
    return 0;
}

EntityId DocumentController::createFlow(EntityId from, EntityId to)
{
    return createFlow(from, to, std::nullopt, std::nullopt);
}

EntityId DocumentController::createFlow(
    EntityId from,
    EntityId to,
    std::optional<QPointF> fromPosition,
    std::optional<QPointF> toPosition)
{
    if ((from == 0) != fromPosition.has_value() || (to == 0) != toPosition.has_value()
        || !canCreateInActiveLayer())
        return 0;
    m_newPlaceholders.remove(from);
    m_newPlaceholders.remove(to);
    ChangeSet changes;
    EntityId createdFrom = 0;
    EntityId createdTo = 0;
    if (from == 0) {
        from = m_document.createCloud(m_activeViewId, vec(*fromPosition));
        if (from == 0)
            return 0;
        createdFrom = from;
        assignActiveLayer(from);
        appendAddedRecord(m_document, m_activeViewId, from, changes);
    }
    if (to == 0) {
        to = m_document.createCloud(m_activeViewId, vec(*toPosition));
        if (to == 0) {
            if (createdFrom != 0)
                m_document.remove(createdFrom);
            return 0;
        }
        createdTo = to;
        assignActiveLayer(to);
        appendAddedRecord(m_document, m_activeViewId, to, changes);
    }
    const EntityId id = m_document.createFlow(m_activeViewId, from, to);
    if (id == 0) {
        if (createdFrom != 0)
            m_document.remove(createdFrom);
        if (createdTo != 0)
            m_document.remove(createdTo);
        return 0;
    }
    assignActiveLayer(id);
    appendAddedRecord(m_document, m_activeViewId, id, changes);
    appendCreatedFlowConnectors(m_activeViewId, activeLayerId(), {id}, changes);
    pushChanges(changes, true);
    return id;
}

EntityId DocumentController::createConnector(EntityId from, EntityId to, ConnectorPolarity polarity)
{
    if (!canCreateInActiveLayer())
        return 0;
    m_newPlaceholders.remove(from);
    m_newPlaceholders.remove(to);
    const EntityId existing = m_document.findConnector(from, to);
    if (existing != 0) {
        ChangeSet changes;
        const ViewDefinition &view = m_document.view(m_activeViewId);
        if (!view.isProjected(existing)) {
            ViewProjection projection;
            projection.layerId = activeLayerId();
            projection.route = defaultConnectorRoute();
            ElementViewChangeRecord record;
            record.viewId = m_activeViewId;
            record.id = existing;
            if (m_document.addProjection(m_activeViewId, existing, projection)) {
                record.after = m_document.captureProjection(m_activeViewId, existing);
                changes.projectionRecords.push_back(std::move(record));
            }
        }
        const auto *connector = dynamic_cast<const Connector *>(m_document.find(existing));
        if (connector && connector->polarity() != polarity) {
            ElementChangeRecord record;
            record.id = existing;
            record.kind = ElementKind::Connector;
            record.before = m_document.capture(existing);
            m_document.setConnectorAnnotations(existing, polarity, connector->hasDelayMark());
            record.after = m_document.capture(existing);
            changes.records.push_back(std::move(record));
        }
        if (!changes.records.isEmpty() || !changes.projectionRecords.isEmpty())
            pushChanges(changes, true);
        return existing;
    }
    const EntityId id = m_document.createConnector(m_activeViewId, from, to, polarity);
    if (id != 0 && assignActiveLayer(id)) {
        ChangeSet changes;
        appendAddedRecord(m_document, m_activeViewId, id, changes);
        pushChanges(changes, true);
    }
    return id;
}

EntityId DocumentController::createCloud(const QPointF &position)
{
    if (!canCreateInActiveLayer())
        return 0;
    const EntityId id = m_document.createCloud(m_activeViewId, vec(position));
    if (id != 0 && assignActiveLayer(id)) {
        ChangeSet changes;
        appendAddedRecord(m_document, m_activeViewId, id, changes);
        pushChanges(changes, true);
    }
    return id;
}

EntityId DocumentController::createComment(const QString &text, const QPointF &position)
{
    if (!canCreateInActiveLayer())
        return 0;
    const EntityId id = m_document.createComment(m_activeViewId, text, vec(position));
    if (id != 0 && assignActiveLayer(id)) {
        ChangeSet changes;
        appendAddedRecord(m_document, m_activeViewId, id, changes);
        pushChanges(changes, true);
    }
    return id;
}

EntityId DocumentController::createLoopIdentifier(
    LoopKind kind, LoopDirection direction, const QString &name, const QPointF &position)
{
    if (!canCreateInActiveLayer())
        return 0;
    const EntityId id = m_document.createLoopIdentifier(m_activeViewId, kind, direction, name, vec(position));
    if (id != 0 && assignActiveLayer(id)) {
        ChangeSet changes;
        appendAddedRecord(m_document, m_activeViewId, id, changes);
        pushChanges(changes, true);
    }
    return id;
}

EntityId DocumentController::createChart(const ChartDefinition::Data &data, const QPointF &position)
{
    if (!canCreateInActiveLayer())
        return 0;
    const EntityId id = m_document.createChart(m_activeViewId, data, vec(position));
    if (id != 0 && assignActiveLayer(id)) {
        ChangeSet changes;
        appendAddedRecord(m_document, m_activeViewId, id, changes);
        pushChanges(changes, true);
    }
    return id;
}

bool DocumentController::setChart(EntityId id, const ChartDefinition::Data &data)
{
    const auto *chart = dynamic_cast<const ChartDefinition *>(m_document.find(id));
    if (!chart || chart->data() == data)
        return chart != nullptr;
    ElementChangeRecord record;
    record.id = id;
    record.kind = ElementKind::Chart;
    record.before = m_document.capture(id);
    if (!m_document.setChart(id, data))
        return false;
    record.after = m_document.capture(id);
    pushChanges(ChangeSet {{std::move(record)}}, true);
    return true;
}

bool DocumentController::resizeChart(EntityId id, const ChartDefinition::Data &data, const QPointF &position)
{
    const auto *chart = dynamic_cast<const ChartDefinition *>(m_document.find(id));
    const ViewDefinition &view = m_document.view(m_activeViewId);
    if (!chart || !view.isProjected(id) || !canEditFromCanvas(id))
        return false;
    const Vec2 currentPosition = view.position(id);
    if (chart->data() == data && currentPosition == vec(position))
        return true;
    ChangeSet changes;
    const ChartDefinition::Data original = chart->data();
    if (!(original == data)) {
        ElementChangeRecord record;
        record.id = id;
        record.kind = ElementKind::Chart;
        record.before = m_document.capture(id);
        if (!m_document.setChart(id, data))
            return false;
        record.after = m_document.capture(id);
        changes.records.push_back(std::move(record));
    }
    if (currentPosition != vec(position)) {
        ElementViewChangeRecord record;
        record.viewId = m_activeViewId;
        record.id = id;
        record.before = m_document.captureProjection(m_activeViewId, id);
        if (!m_document.setPosition(m_activeViewId, id, vec(position))) {
            if (!(original == data))
                m_document.setChart(id, original);
            return false;
        }
        record.after = m_document.captureProjection(m_activeViewId, id);
        changes.projectionRecords.push_back(std::move(record));
    }
    pushChanges(changes, true);
    return true;
}

EntityId DocumentController::createSliderGroup(const SliderGroupDefinition::Data &data, const QPointF &position)
{
    if (!canCreateInActiveLayer())
        return 0;
    const EntityId id = m_document.createSliderGroup(m_activeViewId, data, vec(position));
    if (id != 0 && assignActiveLayer(id)) {
        ChangeSet changes;
        appendAddedRecord(m_document, m_activeViewId, id, changes);
        pushChanges(changes, true);
    }
    return id;
}

bool DocumentController::setSliderGroup(EntityId id, const SliderGroupDefinition::Data &data)
{
    const auto *group = dynamic_cast<const SliderGroupDefinition *>(m_document.find(id));
    if (!group || group->data() == data)
        return group != nullptr;
    ElementChangeRecord record;
    record.id = id;
    record.kind = ElementKind::SliderGroup;
    record.before = m_document.capture(id);
    if (!m_document.setSliderGroup(id, data))
        return false;
    record.after = m_document.capture(id);
    pushChanges(ChangeSet {{std::move(record)}}, true);
    return true;
}

bool DocumentController::resizeSliderGroup(EntityId id, const SliderGroupDefinition::Data &data,
    const QPointF &position)
{
    const auto *group = dynamic_cast<const SliderGroupDefinition *>(m_document.find(id));
    const ViewDefinition &view = m_document.view(m_activeViewId);
    if (!group || !view.isProjected(id) || !canEditFromCanvas(id))
        return false;
    const Vec2 currentPosition = view.position(id);
    if (group->data() == data && currentPosition == vec(position))
        return true;
    ChangeSet changes;
    const SliderGroupDefinition::Data original = group->data();
    if (!(original == data)) {
        ElementChangeRecord record;
        record.id = id;
        record.kind = ElementKind::SliderGroup;
        record.before = m_document.capture(id);
        if (!m_document.setSliderGroup(id, data))
            return false;
        record.after = m_document.capture(id);
        changes.records.push_back(std::move(record));
    }
    if (currentPosition != vec(position)) {
        ElementViewChangeRecord record;
        record.viewId = m_activeViewId;
        record.id = id;
        record.before = m_document.captureProjection(m_activeViewId, id);
        if (!m_document.setPosition(m_activeViewId, id, vec(position))) {
            if (!(original == data))
                m_document.setSliderGroup(id, original);
            return false;
        }
        record.after = m_document.captureProjection(m_activeViewId, id);
        changes.projectionRecords.push_back(std::move(record));
    }
    pushChanges(changes, true);
    return true;
}

EntityId DocumentController::copyChartToLayer(EntityId id, LayerId layerId)
{
    return copyViewElementToLayer(id, layerId);
}

EntityId DocumentController::copySliderGroupToLayer(EntityId id, LayerId layerId)
{
    return copyViewElementToLayer(id, layerId);
}

EntityId DocumentController::copyViewElementToLayer(EntityId id, LayerId layerId)
{
    const DocumentElement *element = m_document.find(id);
    const LayerData *targetLayer = m_document.view(m_activeViewId).findLayer(layerId);
    if (!element || (element->kind() != ElementKind::Chart && element->kind() != ElementKind::SliderGroup)
        || !m_document.view(m_activeViewId).isProjected(id) || !targetLayer || !targetLayer->visible
        || targetLayer->locked || !canEditFromCanvas(id))
        return 0;
    ChangeSet changes;
    const EntityId created = appendCopiedPrivateElement(m_activeViewId, m_activeViewId, layerId, id, changes,
        QPointF(24.0, 24.0));
    if (created == 0)
        return 0;
    pushChanges(changes, true);
    return created;
}

void DocumentController::removeElements(const QVector<EntityId> &ids)
{
    const QHash<EntityId, ElementSnapshot> loopsBefore = loopSnapshots(m_document);
    const QHash<EntityId, ElementSnapshot> sliderGroupsBefore = sliderGroupSnapshots(m_document);
    ChangeSet changes;
    QHash<EntityId, ElementKind> kinds;
    std::unordered_set<EntityId> included;
    for (EntityId id : ids) {
        for (EntityId affected : m_document.cascade(id)) {
            kinds.insert(affected, m_document.find(affected)->kind());
            if (included.insert(affected).second)
                changes.records.push_back(removedRecord(m_document, affected));
        }
    }
    std::stable_sort(changes.records.begin(), changes.records.end(), [](const ElementChangeRecord &left,
        const ElementChangeRecord &right) {
        return removalRank(left.kind) < removalRank(right.kind);
    });
    for (const ElementChangeRecord &record : changes.records) {
        for (const ViewDefinition *view : m_document.views()) {
            const auto projection = m_document.captureProjection(view->id(), record.id);
            if (!projection)
                continue;
            changes.projectionRecords.push_back({view->id(), record.id, projection, std::nullopt});
        }
    }
    std::stable_sort(changes.projectionRecords.begin(), changes.projectionRecords.end(),
        [&kinds](const ElementViewChangeRecord &left, const ElementViewChangeRecord &right) {
            return removalRank(kinds.value(left.id)) < removalRank(kinds.value(right.id));
        });
    for (EntityId id : ids)
        m_document.remove(id);
    prependSliderGroupUpdates(m_document, sliderGroupsBefore, changes);
    appendLoopUpdates(m_document, loopsBefore, changes);
    if (!changes.records.empty())
        pushChanges(changes, true);
}

bool DocumentController::renameElement(EntityId id, const QString &name)
{
    if (!m_document.find(id))
        return false;
    ElementChangeRecord record;
    record.id = id;
    record.kind = m_document.find(id)->kind();
    record.before = m_document.capture(id);
    QHash<EntityId, ElementSnapshot> chartsBefore;
    for (const DocumentElement &element : m_document.elements()) {
        if (element.kind() == ElementKind::Chart)
            chartsBefore.insert(element.id(), *m_document.capture(element.id()));
    }
    if (!m_document.rename(id, name))
        return false;
    m_newPlaceholders.remove(id);
    record.after = m_document.capture(id);
    if (*record.before == *record.after)
        return true;
    ChangeSet changes;
    changes.records.push_back(std::move(record));
    for (auto it = chartsBefore.constBegin(); it != chartsBefore.constEnd(); ++it) {
        const auto after = m_document.capture(it.key());
        if (!after || it.value() == *after)
            continue;
        ElementChangeRecord chartRecord;
        chartRecord.id = it.key();
        chartRecord.kind = ElementKind::Chart;
        chartRecord.before = it.value();
        chartRecord.after = *after;
        changes.records.push_back(std::move(chartRecord));
    }
    pushChanges(changes, true);
    return true;
}

void DocumentController::setEquation(EntityId id, const QString &equation)
{
    if (!m_document.find(id))
        return;
    ElementChangeRecord record;
    record.id = id;
    record.kind = m_document.find(id)->kind();
    record.before = m_document.capture(id);
    if (!m_document.setEquation(id, equation))
        return;
    m_newPlaceholders.remove(id);
    record.after = m_document.capture(id);
    pushChanges(ChangeSet {{std::move(record)}}, true);
}

bool DocumentController::setModelParameterValue(EntityId id, double value)
{
    if (!std::isfinite(value) || !m_document.isModelParameter(id))
        return false;
    if (m_document.scalarLiteralTargetKind(id) == ScalarLiteralTargetKind::StockInitialValue)
        setInitialEquation(id, QString::number(value, 'g', 17));
    else
        setEquation(id, QString::number(value, 'g', 17));
    return true;
}

std::optional<int> DocumentController::applyModelParameterValues(const QVector<QPair<EntityId, double>> &values,
    const QVector<QPair<EntityId, QString>> &choices)
{
    QSet<EntityId> unique;
    for (const auto &entry : values) {
        if (!std::isfinite(entry.second) || !m_document.isModelParameter(entry.first)
            || !m_document.scalarLiteralTargetKind(entry.first) || unique.contains(entry.first))
            return std::nullopt;
        unique.insert(entry.first);
    }
    for (const auto &entry : choices) {
        const auto *lookup = dynamic_cast<const Lookup *>(m_document.find(entry.first));
        if (!lookup || !lookup->isModelParameter() || !lookup->alternatives().find(entry.second)
            || unique.contains(entry.first))
            return std::nullopt;
        unique.insert(entry.first);
    }

    ChangeSet changes;
    for (const auto &entry : values) {
        const std::optional<double> current = m_document.scalarLiteralTargetValue(entry.first);
        if (current && *current == entry.second)
            continue;
        ElementChangeRecord record;
        record.id = entry.first;
        record.kind = m_document.find(entry.first)->kind();
        record.before = m_document.capture(entry.first);
        const QString text = QString::number(entry.second, 'g', 17);
        const bool applied = m_document.scalarLiteralTargetKind(entry.first) == ScalarLiteralTargetKind::StockInitialValue
            ? m_document.setInitialEquation(entry.first, text)
            : m_document.setEquation(entry.first, text);
        if (!applied) {
            for (auto it = changes.records.rbegin(); it != changes.records.rend(); ++it)
                m_document.apply(*it->before);
            return std::nullopt;
        }
        record.after = m_document.capture(entry.first);
        if (*record.before != *record.after)
            changes.records.push_back(std::move(record));
    }
    for (const auto &entry : choices) {
        const auto *lookup = static_cast<const Lookup *>(m_document.find(entry.first));
        if (lookup->alternatives().defaultChoiceKey() == entry.second)
            continue;
        ElementChangeRecord record;
        record.id = entry.first;
        record.kind = ElementKind::Lookup;
        record.before = m_document.capture(entry.first);
        if (!m_document.setModelParameterChoice(entry.first, entry.second)) {
            for (auto it = changes.records.rbegin(); it != changes.records.rend(); ++it)
                m_document.apply(*it->before);
            return std::nullopt;
        }
        record.after = m_document.capture(entry.first);
        if (*record.before != *record.after)
            changes.records.push_back(std::move(record));
    }
    if (changes.records.isEmpty())
        return 0;
    pushChanges(changes, true);
    return static_cast<int>(changes.records.size());
}

void DocumentController::setInitialEquation(EntityId id, const QString &equation)
{
    if (!m_document.find(id))
        return;
    ElementChangeRecord record;
    record.id = id;
    record.kind = m_document.find(id)->kind();
    record.before = m_document.capture(id);
    if (!m_document.setInitialEquation(id, equation))
        return;
    m_newPlaceholders.remove(id);
    record.after = m_document.capture(id);
    pushChanges(ChangeSet {{std::move(record)}}, true);
}

void DocumentController::setUnit(EntityId id, const QString &unit)
{
    if (!m_document.find(id))
        return;
    ElementChangeRecord record;
    record.id = id;
    record.kind = m_document.find(id)->kind();
    record.before = m_document.capture(id);
    if (!m_document.setUnit(id, unit))
        return;
    record.after = m_document.capture(id);
    pushChanges(ChangeSet {{std::move(record)}}, true);
}

void DocumentController::setComment(EntityId id, const QString &comment)
{
    if (!m_document.find(id))
        return;
    ElementChangeRecord record;
    record.id = id;
    record.kind = m_document.find(id)->kind();
    record.before = m_document.capture(id);
    if (!m_document.setComment(id, comment))
        return;
    record.after = m_document.capture(id);
    pushChanges(ChangeSet {{std::move(record)}}, true);
}

void DocumentController::setCommentContent(EntityId id, const QString &content)
{
    const auto *comment = dynamic_cast<const Comment *>(m_document.find(id));
    if (!comment || comment->content() == content)
        return;
    ElementChangeRecord record;
    record.id = id;
    record.kind = ElementKind::Comment;
    record.before = m_document.capture(id);
    if (!m_document.setCommentContent(id, content))
        return;
    record.after = m_document.capture(id);
    pushChanges(ChangeSet {{std::move(record)}}, true);
}

bool DocumentController::setLoopIdentifier(
    EntityId id, LoopKind kind, LoopDirection direction, const QString &name)
{
    const auto *loop = dynamic_cast<const LoopIdentifier *>(m_document.find(id));
    if (!loop)
        return false;
    if (loop->loopKind() == kind && loop->direction() == direction && loop->name() == name)
        return true;
    const QHash<EntityId, ElementSnapshot> before = loopSnapshots(m_document);
    if (!m_document.setLoopIdentifier(id, kind, direction, name))
        return false;
    ChangeSet changes;
    appendLoopUpdates(m_document, before, changes);
    if (!changes.records.isEmpty())
        pushChanges(changes, true);
    return true;
}

bool DocumentController::setLookup(EntityId id, const std::optional<LookupDefinition> &lookup)
{
    if (!m_document.find(id))
        return false;
    ElementChangeRecord record;
    record.id = id;
    record.kind = m_document.find(id)->kind();
    record.before = m_document.capture(id);
    if (!m_document.setLookup(id, lookup))
        return false;
    record.after = m_document.capture(id);
    pushChanges(ChangeSet {{std::move(record)}}, true);
    return true;
}

bool DocumentController::setLookupAlternatives(EntityId id, const LookupAlternatives &alternatives)
{
    if (!m_document.find(id))
        return false;
    ElementChangeRecord record;
    record.id = id;
    record.kind = m_document.find(id)->kind();
    record.before = m_document.capture(id);
    if (!m_document.setLookupAlternatives(id, alternatives))
        return false;
    record.after = m_document.capture(id);
    pushChanges(ChangeSet {{std::move(record)}}, true);
    return true;
}

bool DocumentController::setModelParameterChoice(EntityId id, const QString &choiceKey)
{
    const auto *lookup = dynamic_cast<const Lookup *>(m_document.find(id));
    if (!lookup || !lookup->isModelParameter())
        return false;
    if (lookup->alternatives().defaultChoiceKey() == choiceKey)
        return true;
    ElementChangeRecord record;
    record.id = id;
    record.kind = ElementKind::Lookup;
    record.before = m_document.capture(id);
    if (!m_document.setModelParameterChoice(id, choiceKey))
        return false;
    record.after = m_document.capture(id);
    pushChanges(ChangeSet {{std::move(record)}}, true);
    return true;
}

bool DocumentController::setDataDefinition(EntityId id, const QString &equation, DataInterpolationMode mode,
    const DataSeries &series)
{
    if (!m_document.find(id))
        return false;
    ElementChangeRecord record;
    record.id = id;
    record.kind = m_document.find(id)->kind();
    record.before = m_document.capture(id);
    if (!m_document.setDataDefinition(id, equation, mode, series))
        return false;
    record.after = m_document.capture(id);
    pushChanges(ChangeSet {{std::move(record)}}, true);
    return true;
}

bool DocumentController::applyDefinition(const ElementSnapshot &data)
{
    const DocumentElement *element = m_document.find(data.id);
    if (!element)
        return false;
    ElementChangeRecord record;
    record.id = data.id;
    record.kind = element->kind();
    record.before = m_document.capture(data.id);
    if (!m_document.apply(data))
        return false;
    record.after = m_document.capture(data.id);
    if (*record.before == *record.after)
        return true;
    pushChanges(ChangeSet {{std::move(record)}}, true);
    return true;
}

bool DocumentController::defineMacro(const MacroDefinitionData &macro)
{
    if (!m_document.defineMacro(macro))
        return false;
    const MacroSignature signature {normalizeIdentifier(macro.displayName), int(macro.parameters.size()),
        int(macro.outputs.size()) + 1};
    auto *command = new DocumentCommand([this, signature, macro](bool after) {
        if (after)
            m_document.defineMacro(macro);
        else
            m_document.removeMacro(signature);
        notifyDefinitionChange();
    }, true);
    command->setText(tr("Define macro"));
    m_undoStack.push(command);
    notifyDefinitionChange();
    return true;
}

bool DocumentController::setMacro(const MacroSignature &signature, const MacroDefinitionData &macro)
{
    const MacroDefinition *existing = m_document.findMacroByNameKey(signature.nameKey, signature.parameterCount, signature.outputCount);
    if (!existing)
        return false;
    const MacroDefinitionData previous = existing->data();
    if (!m_document.updateMacro(signature, macro))
        return false;
    const MacroSignature updated {normalizeIdentifier(macro.displayName), int(macro.parameters.size()),
        int(macro.outputs.size()) + 1};
    auto *command = new DocumentCommand([this, signature, updated, macro, previous](bool after) {
        if (after)
            m_document.updateMacro(signature, macro);
        else
            m_document.updateMacro(updated, previous);
        notifyDefinitionChange();
    }, true);
    command->setText(tr("Edit macro"));
    m_undoStack.push(command);
    notifyDefinitionChange();
    return true;
}

bool DocumentController::removeMacro(const MacroSignature &signature)
{
    const MacroDefinition *existing = m_document.findMacroByNameKey(signature.nameKey, signature.parameterCount, signature.outputCount);
    if (!existing)
        return false;
    const MacroDefinitionData macro = existing->data();
    if (!m_document.removeMacro(signature))
        return false;
    auto *command = new DocumentCommand([this, signature, macro](bool after) {
        if (after)
            m_document.removeMacro(signature);
        else
            m_document.defineMacro(macro);
        notifyDefinitionChange();
    }, true);
    command->setText(tr("Remove macro"));
    m_undoStack.push(command);
    notifyDefinitionChange();
    return true;
}

bool DocumentController::defineAssertion(const ConditionalAssertionData &assertion)
{
    if (!m_document.defineAssertion(assertion))
        return false;
    const QString nameKey = normalizeIdentifier(assertion.displayName);
    auto *command = new DocumentCommand([this, nameKey, assertion](bool after) {
        if (after)
            m_document.defineAssertion(assertion);
        else
            m_document.removeAssertion(nameKey);
        notifyDefinitionChange();
    }, true);
    command->setText(tr("Define assertion"));
    m_undoStack.push(command);
    notifyDefinitionChange();
    return true;
}

bool DocumentController::setAssertion(const QString &nameKey, const ConditionalAssertionData &assertion)
{
    const ConditionalAssertion *existing = m_document.findAssertion(nameKey);
    if (!existing)
        return false;
    const ConditionalAssertionData previous = existing->data();
    if (previous == assertion)
        return true;
    if (!m_document.setAssertion(nameKey, assertion))
        return false;
    const QString updated = normalizeIdentifier(assertion.displayName);
    auto *command = new DocumentCommand([this, nameKey, updated, assertion, previous](bool after) {
        if (after)
            m_document.setAssertion(nameKey, assertion);
        else
            m_document.setAssertion(updated, previous);
        notifyDefinitionChange();
    }, true);
    command->setText(tr("Edit assertion"));
    m_undoStack.push(command);
    notifyDefinitionChange();
    return true;
}

bool DocumentController::removeAssertion(const QString &nameKey)
{
    const ConditionalAssertion *existing = m_document.findAssertion(nameKey);
    if (!existing)
        return false;
    const ConditionalAssertionData assertion = existing->data();
    int index = 0;
    while (index < static_cast<int>(m_document.assertions().size())
        && m_document.assertions()[index].nameKey() != nameKey) {
        ++index;
    }
    if (!m_document.removeAssertion(nameKey))
        return false;
    auto *command = new DocumentCommand([this, nameKey, assertion, index](bool after) {
        if (after)
            m_document.removeAssertion(nameKey);
        else
            m_document.restoreAssertion(assertion, index);
        notifyDefinitionChange();
    }, true);
    command->setText(tr("Remove assertion"));
    m_undoStack.push(command);
    notifyDefinitionChange();
    return true;
}

void DocumentController::notifyDefinitionChange()
{
    ChangeNotification notification;
    applyModelChangeEffects(SimulationEditEffects {true, true, true}, notification);
    notify(notification);
}

bool DocumentController::setParameterRange(EntityId id, const std::optional<SimulationRange> &range)
{
    if (!m_document.find(id))
        return false;
    ElementChangeRecord record;
    record.id = id;
    record.kind = m_document.find(id)->kind();
    record.before = m_document.capture(id);
    if (!m_document.setParameterRange(id, range))
        return false;
    record.after = m_document.capture(id);
    if (*record.before == *record.after)
        return true;
    pushChanges(ChangeSet {{std::move(record)}}, true);
    return true;
}

bool DocumentController::setModelParameter(EntityId id, bool parameter)
{
    if (!m_document.find(id))
        return false;
    ElementChangeRecord record;
    record.id = id;
    record.kind = m_document.find(id)->kind();
    record.before = m_document.capture(id);
    if (!m_document.setModelParameter(id, parameter))
        return false;
    record.after = m_document.capture(id);
    if (*record.before == *record.after)
        return true;
    pushChanges(ChangeSet {{std::move(record)}}, true);
    return true;
}

bool DocumentController::setSimulationSettings(const SimulationSettings &settings)
{
    if (!settings.isValid())
        return false;
    const SimulationSettings before = m_document.simulationSettings();
    if (before == settings)
        return true;
    m_undoStack.push(new SimulationSettingsCommand(
        [this](const SimulationSettings &value) {
            if (!m_document.setSimulationSettings(value))
                return;
            notifyDefinitionChange();
        },
        before, settings));
    return true;
}

bool DocumentController::setInteractiveSimulationSettings(const InteractiveSimulationSettings &settings)
{
    if (!settings.isValid())
        return false;
    const InteractiveSimulationSettings before = m_document.interactiveSimulationSettings();
    if (before == settings)
        return true;
    m_undoStack.push(new InteractiveSimulationSettingsCommand(
        [this](const InteractiveSimulationSettings &value) {
            if (!m_document.setInteractiveSimulationSettings(value))
                return;
            notify(ChangeNotification {});
        },
        before, settings));
    return true;
}

bool DocumentController::setMonteCarloSettings(const MonteCarloSettings &settings)
{
    if (settings.sampleCount <= 0)
        return false;
    const MonteCarloSettings before = m_document.monteCarloSettings();
    if (before == settings)
        return true;
    m_undoStack.push(new MonteCarloSettingsCommand(
        [this](const MonteCarloSettings &value) {
            if (!m_document.setMonteCarloSettings(value))
                return;
            notify(ChangeNotification {});
        },
        before, settings));
    return true;
}

bool DocumentController::setNoiseSeed(std::optional<quint32> seed)
{
    if (m_document.noiseSeed() == seed)
        return true;
    const ModelElement *existing = m_document.findByNameKey(QStringLiteral("noise_seed"));
    ElementChangeRecord record;
    record.kind = ElementKind::Variable;
    if (existing)
        record.before = m_document.capture(existing->id());
    if (!m_document.setNoiseSeed(seed))
        return false;
    const ModelElement *updated = m_document.findByNameKey(QStringLiteral("noise_seed"));
    record.id = updated ? updated->id() : existing->id();
    if (updated)
        record.after = m_document.capture(updated->id());
    pushChanges(ChangeSet {{std::move(record)}}, true);
    return true;
}

void DocumentController::setFontStyle(EntityId id, const QFont &font)
{
    const QFont defaultFont;
    const FontStyle style = font.family() == defaultFont.family() && font.pointSize() == defaultFont.pointSize()
        ? FontStyle {} : FontStyle {font.family(), font.pointSize()};
    const ViewDefinition &view = m_document.view(m_activeViewId);
    if (!m_document.find(id) || view.fontStyle(id) == style)
        return;
    ElementViewChangeRecord record;
    record.viewId = m_activeViewId;
    record.id = id;
    record.before = m_document.captureProjection(m_activeViewId, id);
    if (!m_document.setFontStyle(m_activeViewId, id, style))
        return;
    record.after = m_document.captureProjection(m_activeViewId, id);
    pushChanges(ChangeSet {{}, {std::move(record)}}, true);
}

void DocumentController::moveElements(const QVector<std::pair<EntityId, QPointF>> &positions)
{
    const ViewDefinition &view = m_document.view(m_activeViewId);
    QHash<EntityId, ElementViewSnapshot> before;
    for (const DocumentElement *element : view.projectedElements())
        before.insert(element->id(), *m_document.captureProjection(m_activeViewId, element->id()));
    for (const auto &entry : positions) {
        if (view.isProjected(entry.first) && point(view.position(entry.first)) != entry.second)
            m_document.setPosition(m_activeViewId, entry.first, vec(entry.second));
    }
    ChangeSet changes;
    for (auto it = before.constBegin(); it != before.constEnd(); ++it) {
        const auto after = m_document.captureProjection(m_activeViewId, it.key());
        if (!after || *after == it.value())
            continue;
        changes.projectionRecords.push_back({m_activeViewId, it.key(), it.value(), after});
    }
    if (!changes.projectionRecords.empty())
        pushChanges(changes, true);
}

bool DocumentController::reconnectFlow(EntityId id, EntityId from, EntityId to)
{
    const Flow *flow = dynamic_cast<const Flow *>(m_document.find(id));
    if (!flow)
        return false;
    if (flow->endpoints().from == from && flow->endpoints().to == to)
        return true;
    ChangeSet changes;
    for (const ViewDefinition *view : m_document.views()) {
        const auto before = m_document.captureProjection(view->id(), id);
        if (before)
            changes.projectionRecords.push_back({view->id(), id, before, std::nullopt});
    }
    ElementChangeRecord record;
    record.id = id;
    record.kind = ElementKind::Flow;
    record.before = m_document.capture(id);
    if (!m_document.reconnectFlow(id, from, to))
        return false;
    record.after = m_document.capture(id);
    changes.records.push_back(std::move(record));
    for (auto it = changes.projectionRecords.begin(); it != changes.projectionRecords.end();) {
        it->after = m_document.captureProjection(it->viewId, id);
        if (it->before && it->after && *it->before == *it->after)
            it = changes.projectionRecords.erase(it);
        else
            ++it;
    }
    pushChanges(changes, true);
    return true;
}

bool DocumentController::reconnectConnector(EntityId id, EntityId from, EntityId to)
{
    const Connector *connector = dynamic_cast<const Connector *>(m_document.find(id));
    if (!connector)
        return false;
    if (connector->from() == from && connector->to() == to)
        return true;
    ElementChangeRecord record;
    record.id = id;
    record.kind = ElementKind::Connector;
    record.before = m_document.capture(id);
    if (!m_document.reconnectConnector(id, from, to))
        return false;
    record.after = m_document.capture(id);
    pushChanges(ChangeSet {{std::move(record)}}, true);
    return true;
}

bool DocumentController::setConnectorAnnotations(EntityId id, ConnectorPolarity polarity, bool delayMark)
{
    const auto *connector = dynamic_cast<const Connector *>(m_document.find(id));
    if (!connector)
        return false;
    if (connector->polarity() == polarity && connector->hasDelayMark() == delayMark)
        return true;
    ElementChangeRecord record;
    record.id = id;
    record.kind = ElementKind::Connector;
    record.before = m_document.capture(id);
    if (!m_document.setConnectorAnnotations(id, polarity, delayMark))
        return false;
    record.after = m_document.capture(id);
    pushChanges(ChangeSet {{std::move(record)}}, true);
    return true;
}

void DocumentController::setRoute(EntityId id, const Route &route)
{
    const ViewDefinition &view = m_document.view(m_activeViewId);
    if (!m_document.find(id) || view.route(id) == route)
        return;
    ElementViewChangeRecord record;
    record.viewId = m_activeViewId;
    record.id = id;
    record.before = m_document.captureProjection(m_activeViewId, id);
    if (!m_document.setRoute(m_activeViewId, id, route))
        return;
    record.after = m_document.captureProjection(m_activeViewId, id);
    pushChanges(ChangeSet {{}, {std::move(record)}}, true);
}

LayerId DocumentController::activeLayerId() const
{
    return m_activeLayerIds.value(m_activeViewId, m_document.view(m_activeViewId).defaultLayerId());
}

bool DocumentController::setActiveLayerId(LayerId id)
{
    if (!m_document.view(m_activeViewId).findLayer(id))
        return false;
    m_activeLayerIds.insert(m_activeViewId, id);
    return true;
}

bool DocumentController::canCreateInActiveLayer() const
{
    const LayerData *layer = m_document.view(m_activeViewId).findLayer(activeLayerId());
    return layer && layer->visible && !layer->locked;
}

bool DocumentController::canEditFromCanvas(EntityId id) const
{
    const ViewDefinition &view = m_document.view(m_activeViewId);
    const LayerData *layer = view.findLayer(view.layerId(id));
    return view.isProjected(id) && layer && !layer->locked;
}

LayerId DocumentController::createLayer(const QString &name)
{
    QString candidate = name.trimmed();
    const ViewDefinition &view = m_document.view(m_activeViewId);
    if (candidate.isEmpty()) {
        for (int suffix = 1;; ++suffix) {
            candidate = QStringLiteral("Layer %1").arg(suffix);
            bool used = false;
            for (const LayerData &layer : view.layers()) {
                if (layer.name.compare(candidate, Qt::CaseInsensitive) == 0)
                    used = true;
            }
            if (!used)
                break;
        }
    }
    const LayerId id = m_document.createLayer(m_activeViewId, candidate);
    if (id == 0)
        return 0;
    LayerChangeRecord record;
    record.viewId = m_activeViewId;
    record.id = id;
    record.after = *view.findLayer(id);
    record.afterIndex = view.layerIndex(id);
    pushChanges(ChangeSet {{}, {}, {record}}, true);
    return id;
}

bool DocumentController::renameLayer(LayerId id, const QString &name)
{
    LayerChangeRecord record = layerSnapshot(m_document, m_activeViewId, id);
    if (!record.before || !m_document.renameLayer(m_activeViewId, id, name))
        return false;
    const ViewDefinition &view = m_document.view(m_activeViewId);
    record.after = *view.findLayer(id);
    record.afterIndex = view.layerIndex(id);
    if (*record.before == *record.after)
        return true;
    pushChanges(ChangeSet {{}, {}, {record}}, true);
    return true;
}

bool DocumentController::setLayerState(LayerId id, bool visible, bool selectable, bool locked)
{
    LayerChangeRecord record = layerSnapshot(m_document, m_activeViewId, id);
    if (!record.before || !m_document.setLayerState(m_activeViewId, id, visible, selectable, locked))
        return false;
    const ViewDefinition &view = m_document.view(m_activeViewId);
    record.after = *view.findLayer(id);
    record.afterIndex = view.layerIndex(id);
    if (*record.before == *record.after)
        return true;
    pushChanges(ChangeSet {{}, {}, {record}}, true);
    return true;
}

bool DocumentController::moveLayer(LayerId id, int newIndex)
{
    LayerChangeRecord record = layerSnapshot(m_document, m_activeViewId, id);
    if (!record.before || !m_document.moveLayer(m_activeViewId, id, newIndex))
        return false;
    const ViewDefinition &view = m_document.view(m_activeViewId);
    record.after = record.before;
    record.afterIndex = view.layerIndex(id);
    pushChanges(ChangeSet {{}, {}, {record}}, true);
    return true;
}

bool DocumentController::reorderLayers(const QVector<LayerId> &orderedIds)
{
    const auto &layers = m_document.view(m_activeViewId).layers();
    if (orderedIds.size() != layers.size())
        return false;
    QSet<LayerId> unique;
    bool unchanged = true;
    for (int index = 0; index < orderedIds.size(); ++index) {
        if (!m_document.view(m_activeViewId).findLayer(orderedIds[index]) || unique.contains(orderedIds[index]))
            return false;
        unique.insert(orderedIds[index]);
        unchanged = unchanged && layers[index].id == orderedIds[index];
    }
    if (unchanged)
        return true;

    ChangeSet changes;
    for (const LayerData &layer : layers) {
        LayerChangeRecord record;
        record.viewId = m_activeViewId;
        record.id = layer.id;
        record.before = layer;
        record.beforeIndex = m_document.view(m_activeViewId).layerIndex(layer.id);
        changes.layerRecords.push_back(std::move(record));
    }
    for (int index = 0; index < orderedIds.size(); ++index)
        m_document.moveLayer(m_activeViewId, orderedIds[index], index);
    for (LayerChangeRecord &record : changes.layerRecords) {
        record.after = *m_document.view(m_activeViewId).findLayer(record.id);
        record.afterIndex = m_document.view(m_activeViewId).layerIndex(record.id);
    }
    pushChanges(changes, true);
    return true;
}

void DocumentController::appendLayerRecord(LayerId id, const LayerData &before, int beforeIndex,
    ChangeSet &changes)
{
    LayerChangeRecord record;
    record.viewId = m_activeViewId;
    record.id = id;
    record.before = before;
    record.beforeIndex = beforeIndex;
    record.afterIndex = -1;
    changes.layerRecords.push_back(std::move(record));
}

void DocumentController::appendProjectionRemoval(const QVector<EntityId> &ids, ChangeSet &changes)
{
    const QHash<EntityId, ElementSnapshot> loopsBefore = loopSnapshots(m_document);
    const QVector<EntityId> affected = m_document.projectionCascade(m_activeViewId, ids);
    QHash<EntityId, ElementSnapshot> before;
    QHash<EntityId, ElementViewSnapshot> projectionsBefore;
    for (EntityId id : affected) {
        before.insert(id, *m_document.capture(id));
        projectionsBefore.insert(id, *m_document.captureProjection(m_activeViewId, id));
    }
    for (EntityId id : ids)
        m_document.removeProjection(m_activeViewId, id);
    for (EntityId id : affected) {
        if (!m_document.view(m_activeViewId).isProjected(id))
            m_newPlaceholders.remove(id);
        changes.projectionRecords.push_back({m_activeViewId, id, projectionsBefore[id],
            m_document.captureProjection(m_activeViewId, id)});
        const std::optional<ElementSnapshot> after = m_document.capture(id);
        if (!after) {
            ElementChangeRecord semantic;
            semantic.id = id;
            semantic.kind = before[id].kind;
            semantic.before = before[id];
            changes.records.push_back(std::move(semantic));
        }
    }
    appendLoopUpdates(m_document, loopsBefore, changes);
}

void DocumentController::removeProjections(const QVector<EntityId> &ids)
{
    const QSet<EntityId> explicitIds(ids.begin(), ids.end());
    const QVector<EntityId> affected = m_document.projectionCascade(m_activeViewId, ids);
    for (EntityId id : affected) {
        if (!explicitIds.contains(id) && !canEditFromCanvas(id))
            return;
    }
    ChangeSet changes;
    appendProjectionRemoval(ids, changes);
    if (!changes.records.isEmpty() || !changes.projectionRecords.isEmpty())
        pushChanges(changes, true);
}

bool DocumentController::deleteLayer(LayerId id, LayerDeletionMode mode)
{
    const ViewDefinition &view = m_document.view(m_activeViewId);
    if (id == view.defaultLayerId())
        return false;
    const LayerChangeRecord before = layerSnapshot(m_document, m_activeViewId, id);
    if (!before.before)
        return false;
    QVector<EntityId> elements;
    for (const DocumentElement *element : view.projectedElements()) {
        if (view.layerId(element->id()) == id)
            elements.push_back(element->id());
    }
    ChangeSet changes;
    if (mode == LayerDeletionMode::RemoveProjections) {
        const QSet<EntityId> explicitIds(elements.begin(), elements.end());
        const QVector<EntityId> affected = m_document.projectionCascade(m_activeViewId, elements);
        for (EntityId element : affected) {
            if (!explicitIds.contains(element) && !canEditFromCanvas(element))
                return false;
        }
        appendProjectionRemoval(elements, changes);
    } else {
        for (EntityId element : elements) {
            ElementViewChangeRecord record;
            record.viewId = m_activeViewId;
            record.id = element;
            record.before = m_document.captureProjection(m_activeViewId, element);
            m_document.setElementLayer(m_activeViewId, element, view.defaultLayerId());
            record.after = m_document.captureProjection(m_activeViewId, element);
            changes.projectionRecords.push_back(std::move(record));
        }
    }
    appendLayerRecord(id, *before.before, before.beforeIndex, changes);
    if (!m_document.removeLayer(m_activeViewId, id))
        return false;
    if (activeLayerId() == id)
        m_activeLayerIds.insert(m_activeViewId, view.defaultLayerId());
    pushChanges(changes, true);
    return true;
}

void DocumentController::setElementsLayer(const QVector<EntityId> &ids, LayerId layerId)
{
    const ViewDefinition &view = m_document.view(m_activeViewId);
    const LayerData *target = view.findLayer(layerId);
    if (!target || target->locked)
        return;
    ChangeSet changes;
    for (EntityId id : ids) {
        if (!canEditFromCanvas(id) || view.layerId(id) == layerId)
            continue;
        ElementViewChangeRecord record;
        record.viewId = m_activeViewId;
        record.id = id;
        record.before = m_document.captureProjection(m_activeViewId, id);
        m_document.setElementLayer(m_activeViewId, id, layerId);
        record.after = m_document.captureProjection(m_activeViewId, id);
        changes.projectionRecords.push_back(std::move(record));
    }
    if (!changes.projectionRecords.isEmpty())
        pushChanges(changes, true);
}

bool DocumentController::appendAddedProjection(EntityId id, const QPointF &position,
    ChangeSet &changes, QVector<EntityId> &added)
{
    if (!m_document.find(id) || m_document.view(m_activeViewId).isProjected(id))
        return false;
    ViewProjection projection;
    projection.position = vec(position);
    projection.layerId = activeLayerId();
    if (m_document.find(id)->kind() == ElementKind::Connector)
        projection.route = defaultConnectorRoute();
    ElementViewChangeRecord record;
    record.viewId = m_activeViewId;
    record.id = id;
    if (!m_document.addProjection(m_activeViewId, id, projection))
        return false;
    record.after = m_document.captureProjection(m_activeViewId, id);
    changes.projectionRecords.push_back(std::move(record));
    added.push_back(id);
    return true;
}

void DocumentController::appendCreatedFlowConnectors(ViewId viewId, LayerId layerId,
    const QVector<EntityId> &ids, ChangeSet &changes)
{
    const QSet<EntityId> added(ids.begin(), ids.end());
    const ViewDefinition &view = m_document.view(viewId);
    for (const DocumentElement &element : m_document.elements()) {
        if (element.kind() != ElementKind::Connector || view.isProjected(element.id()))
            continue;
        const Connector &connector = static_cast<const Connector &>(element);
        if ((!added.contains(connector.from()) && !added.contains(connector.to()))
            || !view.isProjected(connector.from()) || !view.isProjected(connector.to()))
            continue;
        ViewProjection projection;
        projection.layerId = layerId;
        projection.route = defaultConnectorRoute();
        m_document.addProjection(viewId, element.id(), projection);
        changes.projectionRecords.push_back({viewId, element.id(), std::nullopt,
            m_document.captureProjection(viewId, element.id())});
    }
}

namespace {

QPointF snapPosition(QPointF position)
{
    return {qRound(position.x() / 20.0) * 20.0, qRound(position.y() / 20.0) * 20.0};
}

bool occupiedPosition(const ViewDefinition &view, QPointF candidate)
{
    for (const DocumentElement *element : view.projectedElements()) {
        const Vec2 position = view.position(element->id());
        const QPointF delta = candidate - point(position);
        if (QPointF::dotProduct(delta, delta) < 80.0 * 80.0)
            return true;
    }
    return false;
}

QPointF availableCloudPosition(const ViewDefinition &view, const Flow &flow, EntityId cloud, const QPointF &center)
{
    const bool source = flow.endpoints().from == cloud;
    const EntityId other = source ? flow.endpoints().to : flow.endpoints().from;
    const double direction = source ? -1.0 : 1.0;
    const QPointF anchor = view.isProjected(other) ? point(view.position(other)) : center;
    const QPointF preferred = snapPosition(anchor + QPointF(direction * 160.0, 0.0));
    for (int ring = 0; ring < 32; ++ring) {
        const QVector<QPointF> candidates {
            preferred + QPointF(ring * 20.0, 0.0),
            preferred + QPointF(-ring * 20.0, 0.0),
            preferred + QPointF(0.0, ring * 20.0)
        };
        for (const QPointF &candidate : candidates) {
            const QPointF snapped = snapPosition(candidate);
            if (!occupiedPosition(view, snapped))
                return snapped;
        }
    }
    return preferred;
}

} // namespace

bool DocumentController::addProjection(EntityId id, const QPointF &position)
{
    ProjectionAdditionRequest request;
    request.operation = ProjectionAdditionOperation::AddNodeToCurrentView;
    request.sourceViewId = m_activeViewId;
    request.targetViewId = m_activeViewId;
    request.targetLayerId = activeLayerId();
    request.selectedIds = {id};
    const ProjectionAdditionPlan plan = buildProjectionAdditionPlan(m_document, request);
    if (!plan.issues.isEmpty() || !plan.hasChanges())
        return false;
    QVector<EntityId> added;
    ChangeSet changes;
    if (!appendAddedProjection(id, position, changes, added))
        return false;
    pushChanges(changes, true);
    return true;
}

bool DocumentController::showFlowInCurrentView(EntityId id, const QPointF &center)
{
    ProjectionAdditionRequest request;
    request.operation = ProjectionAdditionOperation::ShowFlowInCurrentView;
    request.sourceViewId = m_activeViewId;
    request.targetViewId = m_activeViewId;
    request.targetLayerId = activeLayerId();
    request.selectedIds = {id};
    const ProjectionAdditionPlan plan = buildProjectionAdditionPlan(m_document, request);
    if (!plan.issues.isEmpty() || !plan.hasChanges())
        return false;
    const auto *flow = dynamic_cast<const Flow *>(m_document.find(id));
    if (!flow)
        return false;
    ChangeSet changes;
    QVector<EntityId> added;
    QVector<EntityId> clouds(plan.automaticClouds.begin(), plan.automaticClouds.end());
    std::sort(clouds.begin(), clouds.end());
    for (EntityId cloud : clouds) {
        const QPointF position = availableCloudPosition(m_document.view(m_activeViewId), *flow, cloud, center);
        if (!appendAddedProjection(cloud, position, changes, added)) {
            applyChanges(changes, false);
            return false;
        }
    }
    const ViewDefinition &view = m_document.view(m_activeViewId);
    const Vec2 from = view.position(flow->endpoints().from);
    const Vec2 to = view.position(flow->endpoints().to);
    const QPointF position {(from.x + to.x) / 2.0, (from.y + to.y) / 2.0};
    if (!appendAddedProjection(id, position, changes, added)) {
        applyChanges(changes, false);
        return false;
    }
    pushChanges(changes, true);
    return true;
}

ProjectionAdditionPlan DocumentController::addToViewPlan(ViewId targetViewId, const QVector<EntityId> &ids) const
{
    ProjectionAdditionRequest request;
    request.operation = ProjectionAdditionOperation::AddSelectionToView;
    request.sourceViewId = m_activeViewId;
    request.targetViewId = targetViewId;
    if (hasView(m_document, targetViewId)) {
        const ViewDefinition &target = m_document.view(targetViewId);
        request.targetLayerId = m_activeLayerIds.value(targetViewId, target.defaultLayerId());
    }
    request.selectedIds = ids;
    return buildProjectionAdditionPlan(m_document, request);
}

bool DocumentController::appendCopiedProjection(ViewId sourceViewId, ViewId targetViewId,
    LayerId targetLayerId, EntityId id, ChangeSet &changes, QVector<EntityId> &added)
{
    const DocumentElement *element = m_document.find(id);
    const ViewProjection *source = m_document.view(sourceViewId).projection(id);
    if (!element || !source || m_document.view(targetViewId).isProjected(id)
        || element->kind() == ElementKind::Comment || element->kind() == ElementKind::LoopIdentifier
        || element->kind() == ElementKind::Chart || element->kind() == ElementKind::SliderGroup)
        return false;
    ViewProjection projection = *source;
    projection.layerId = targetLayerId;
    if (!m_document.addProjection(targetViewId, id, projection))
        return false;
    changes.projectionRecords.push_back({targetViewId, id, std::nullopt,
        m_document.captureProjection(targetViewId, id)});
    added.push_back(id);
    return true;
}

EntityId DocumentController::appendCopiedPrivateElement(ViewId sourceViewId, ViewId targetViewId,
    LayerId targetLayerId, EntityId id, ChangeSet &changes, const QPointF &offset)
{
    const DocumentElement *element = m_document.find(id);
    const ViewProjection *source = m_document.view(sourceViewId).projection(id);
    if (!element || !source)
        return 0;
    EntityId created = 0;
    if (const auto *comment = dynamic_cast<const Comment *>(element)) {
        created = m_document.createComment(targetViewId, comment->content(), source->position);
    } else if (const auto *loop = dynamic_cast<const LoopIdentifier *>(element)) {
        created = m_document.createLoopIdentifier(targetViewId, loop->loopKind(), loop->direction(),
            loop->name(), source->position);
    } else if (const auto *chart = dynamic_cast<const ChartDefinition *>(element)) {
        created = m_document.createChart(targetViewId, chart->data(), source->position);
    } else if (const auto *group = dynamic_cast<const SliderGroupDefinition *>(element)) {
        created = m_document.createSliderGroup(targetViewId, group->data(), source->position);
    } else {
        return 0;
    }
    if (created == 0)
        return 0;
    ViewProjection projection = *source;
    projection.layerId = targetLayerId;
    projection.position = vec(QPointF(source->position.x, source->position.y) + offset);
    if (!m_document.applyProjection({targetViewId, created, projection}))
        return 0;
    changes.records.push_back({created, element->kind(), std::nullopt, m_document.capture(created)});
    changes.projectionRecords.push_back({targetViewId, created, std::nullopt,
        m_document.captureProjection(targetViewId, created)});
    return created;
}

bool DocumentController::addElementsToView(ViewId targetViewId, const QVector<EntityId> &ids, bool cloudConfirmed)
{
    const ProjectionAdditionPlan plan = addToViewPlan(targetViewId, ids);
    if (!plan.issues.isEmpty() || (plan.confirmationRequired && !cloudConfirmed))
        return false;
    if (!plan.hasChanges())
        return true;
    const ViewDefinition &target = m_document.view(targetViewId);
    const LayerId targetLayerId = m_activeLayerIds.value(targetViewId, target.defaultLayerId());
    QVector<EntityId> pending = plan.additions;
    std::sort(pending.begin(), pending.end());

    ChangeSet changes;
    QVector<EntityId> added;
    for (int pass = 0; pass < 3; ++pass) {
        for (EntityId id : pending) {
            const DocumentElement *element = m_document.find(id);
            const bool privateElement = element->kind() == ElementKind::Comment
                || element->kind() == ElementKind::LoopIdentifier || element->kind() == ElementKind::Chart
                || element->kind() == ElementKind::SliderGroup;
            const bool flow = element->kind() == ElementKind::Flow;
            const bool connector = element->kind() == ElementKind::Connector;
            if ((pass == 0 && (flow || connector)) || (pass == 1 && !flow) || (pass == 2 && !connector))
                continue;
            if (!privateElement && target.isProjected(id))
                continue;
            bool copied = false;
            if (privateElement)
                copied = appendCopiedPrivateElement(m_activeViewId, targetViewId, targetLayerId, id, changes) != 0;
            else
                copied = appendCopiedProjection(m_activeViewId, targetViewId, targetLayerId, id, changes, added);
            if (!copied) {
                applyChanges(changes, false);
                return false;
            }
        }
    }
    if (changes.records.isEmpty() && changes.projectionRecords.isEmpty())
        return true;
    pushChanges(changes, true);
    return true;
}

bool DocumentController::canAssociateNewElement(EntityId id, const QString &name) const
{
    if (!m_newPlaceholders.contains(id) || !m_document.find(id))
        return false;
    const ModelElement *existing = m_document.findByName(name);
    return existing && existing->id() != id && !m_document.view(m_activeViewId).isProjected(existing->id());
}

bool DocumentController::associateNewElement(EntityId id, const QString &name)
{
    if (!canAssociateNewElement(id, name))
        return false;
    const ModelElement *existingModel = m_document.findByName(name);
    const EntityId existing = existingModel->id();
    const ElementSnapshot placeholder = *m_document.capture(id);
    const ElementViewSnapshot placeholderProjection = *m_document.captureProjection(m_activeViewId, id);
    ChangeSet changes;
    changes.records.push_back({id, placeholder.kind, placeholder, std::nullopt});
    changes.projectionRecords.push_back({m_activeViewId, id, placeholderProjection, std::nullopt});
    m_document.remove(id);

    m_document.addProjection(m_activeViewId, existing, placeholderProjection.projection);
    changes.projectionRecords.push_back({m_activeViewId, existing, std::nullopt,
        m_document.captureProjection(m_activeViewId, existing)});
    m_newPlaceholders.remove(id);
    pushChanges(changes, true);
    return true;
}

void DocumentController::replaceDocument(Document document)
{
    m_document = std::move(document);
    m_newPlaceholders.clear();
    m_activeLayerIds.clear();
    m_activeViewId = m_document.views().first()->id();
    m_activeLayerIds.insert(m_activeViewId, m_document.view(m_activeViewId).defaultLayerId());
    m_undoStack.clear();
    ChangeNotification notification;
    applyModelChangeEffects(SimulationEditEffects {true, true, true}, notification);
    notification.viewId = m_activeViewId;
    notification.documentReset = true;
    notify(notification);
    emit activeViewChanged(m_activeViewId);
}

ClipboardData DocumentController::copyElements(const QVector<EntityId> &ids) const
{
    ClipboardData clipboard;
    const std::unordered_set<EntityId> selected(ids.begin(), ids.end());
    for (EntityId id : ids) {
        const DocumentElement *element = m_document.find(id);
        if (!element)
            continue;
        if (element->kind() == ElementKind::Flow) {
            const Flow &flow = static_cast<const Flow &>(*element);
            if (!selected.count(flow.endpoints().from) || !selected.count(flow.endpoints().to))
                continue;
        }
        if (element->kind() == ElementKind::Connector) {
            const Connector &connector = static_cast<const Connector &>(*element);
            if (!selected.count(connector.from()) || !selected.count(connector.to()))
                continue;
        }
        clipboard.elements.push_back(*m_document.capture(id));
        clipboard.projections.push_back(*m_document.captureProjection(m_activeViewId, id));
    }
    return clipboard;
}

void DocumentController::rollbackCreated(const QVector<EntityId> &created)
{
    for (auto it = created.rbegin(); it != created.rend(); ++it)
        m_document.remove(*it);
}

QVector<EntityId> DocumentController::pasteClipboard(const ClipboardData &clipboard, const QPointF &offset)
{
    if (!canCreateInActiveLayer())
        return {};
    QHash<EntityId, ElementViewSnapshot> sourceProjections;
    for (const ElementViewSnapshot &projection : clipboard.projections)
        sourceProjections.insert(projection.elementId, projection);
    ChangeSet changes;
    QVector<EntityId> created;
    std::unordered_map<EntityId, EntityId> idMap;
    for (int pass = 0; pass < 4; ++pass) {
        for (const ElementSnapshot &source : clipboard.elements) {
            const bool routed = source.kind == ElementKind::Flow || source.kind == ElementKind::Connector;
            const bool sliderGroup = source.kind == ElementKind::SliderGroup;
            if ((pass == 0 && (routed || sliderGroup)) || (pass == 1 && (source.kind != ElementKind::Flow || sliderGroup))
                || (pass == 2 && (source.kind != ElementKind::Connector || sliderGroup))
                || (pass == 3 && !sliderGroup))
                continue;
            const ViewProjection sourceProjection = sourceProjections.value(source.id).projection;
            const Vec2 position = sourceProjection.position + Vec2({offset.x(), offset.y()});
            EntityId id = 0;
            SliderGroupDefinition::Data sliderData = source.sliderGroupData;
            sliderData.parameterIds.clear();
            if (source.kind == ElementKind::Flow) {
                if (!idMap.count(source.flowEndpoints.from) || !idMap.count(source.flowEndpoints.to))
                    continue;
                id = m_document.createFlow(m_activeViewId, idMap[source.flowEndpoints.from], idMap[source.flowEndpoints.to]);
            } else if (source.kind == ElementKind::Connector) {
                if (!idMap.count(source.from) || !idMap.count(source.to))
                    continue;
                id = m_document.createConnector(m_activeViewId, idMap[source.from], idMap[source.to]);
            } else if (source.kind == ElementKind::Cloud) {
                id = m_document.createCloud(m_activeViewId, position);
            } else if (source.kind == ElementKind::Comment) {
                id = m_document.createComment(m_activeViewId, source.content, position);
            } else if (source.kind == ElementKind::LoopIdentifier) {
                id = m_document.createLoopIdentifier(m_activeViewId, source.loopKind, source.loopDirection,
                    source.loopName, position);
            } else if (source.kind == ElementKind::Chart) {
                id = m_document.createChart(m_activeViewId, source.chartData, position);
            } else if (source.kind == ElementKind::SliderGroup) {
                for (EntityId sourceParameter : source.sliderGroupData.parameterIds) {
                    const auto mapped = idMap.find(sourceParameter);
                    if (mapped != idMap.end() && m_document.isModelParameter(mapped->second))
                        sliderData.parameterIds.push_back(mapped->second);
                }
                id = m_document.createSliderGroup(m_activeViewId, sliderData, position);
            } else if (source.kind == ElementKind::Lookup) {
                id = m_document.createLookup(m_activeViewId, position);
            } else {
                id = m_document.createVariable(m_activeViewId, source.kind, position);
            }
            if (id == 0) {
                rollbackCreated(created);
                return {};
            }
            ElementSnapshot target = source;
            target.id = id;
            if (source.kind == ElementKind::LoopIdentifier)
                target.loopSerial = static_cast<const LoopIdentifier *>(m_document.find(id))->serial();
            if (source.kind <= ElementKind::Lookup)
                target.displayName = uniqueCopyName(m_document, source.displayName);
            if (source.kind == ElementKind::Flow)
                target.flowEndpoints = {idMap[source.flowEndpoints.from], idMap[source.flowEndpoints.to]};
            if (source.kind == ElementKind::Connector) {
                target.from = idMap[source.from];
                target.to = idMap[source.to];
            }
            if (source.kind == ElementKind::SliderGroup)
                target.sliderGroupData = sliderData;
            if (!m_document.apply(target)) {
                rollbackCreated(created);
                return {};
            }
            ViewProjection projection = sourceProjection;
            projection.position = position;
            projection.layerId = activeLayerId();
            if (!m_document.applyProjection({m_activeViewId, id, projection})) {
                rollbackCreated(created);
                return {};
            }
            idMap[source.id] = id;
            created.push_back(id);
            appendAddedRecord(m_document, m_activeViewId, id, changes);
        }
    }
    if (!changes.records.empty())
        pushChanges(changes, true);
    return created;
}

void DocumentController::applyModelChangeEffects(const ChangeSet &changes, ChangeNotification &notification)
{
    SimulationEditEffects effects;
    for (const ElementChangeRecord &record : changes.records)
        addModelChangeEffects(effects, simulationEditEffects(record));
    applyModelChangeEffects(effects, notification);
}

void DocumentController::applyModelChangeEffects(const SimulationEditEffects &effects, ChangeNotification &notification)
{
    if (effects.definitionChanged) {
        ++m_definitionRevision;
        notification.modelDefinitionChanged = true;
    }
    if (effects.planChanged)
        ++m_planRevision;
    notification.evaluationRequired = notification.evaluationRequired || effects.evaluationRequired;
}

void DocumentController::pushChanges(const ChangeSet &changes, bool alreadyApplied)
{
    ChangeNotification notification;
    applyModelChangeEffects(changes, notification);
    m_undoStack.push(new ChangeCommand(
        [this](const ChangeSet &value, bool after) {
            applyChanges(value, after);
        },
        changes,
        alreadyApplied));
    if (alreadyApplied) {
        notification.layersChanged = !changes.layerRecords.isEmpty();
        notification.viewsChanged = !changes.viewRecords.isEmpty();
        for (const ElementChangeRecord &record : changes.records)
            appendSemanticNotification(record, m_activeViewId, m_document, notification);
        for (const ElementViewChangeRecord &record : changes.projectionRecords)
            appendProjectionNotification(record, m_activeViewId, notification);
        notify(notification);
    }
}

void DocumentController::applyRecord(const ElementChangeRecord &record, bool after, ChangeNotification &notification)
{
    const auto &value = after ? record.after : record.before;
    if (value) {
        const bool existed = m_document.find(record.id) != nullptr;
        if (m_document.apply(*value) && existed)
            appendSemanticNotification(record, m_activeViewId, m_document, notification);
    } else {
        m_document.remove(record.id);
    }
}

void DocumentController::applyProjectionRecord(const ElementViewChangeRecord &record, bool after,
    bool preserveDefinition, ChangeNotification &notification)
{
    const auto &value = after ? record.after : record.before;
    if (value) {
        m_document.applyProjection(*value);
    } else if (hasView(m_document, record.viewId) && m_document.view(record.viewId).isProjected(record.id)) {
        const std::optional<ElementSnapshot> definition = preserveDefinition
            ? m_document.capture(record.id) : std::nullopt;
        m_document.removeProjection(record.viewId, record.id);
        if (definition && !m_document.find(record.id))
            m_document.restore(*definition);
    }
    if (after) {
        appendProjectionNotification(record, m_activeViewId, notification);
    } else {
        ElementViewChangeRecord applied = record;
        std::swap(applied.before, applied.after);
        appendProjectionNotification(applied, m_activeViewId, notification);
    }
}

void DocumentController::applyLayerRecord(const LayerChangeRecord &record, bool after,
    ChangeNotification &notification)
{
    const auto &value = after ? record.after : record.before;
    const int index = after ? record.afterIndex : record.beforeIndex;
    if (value)
        m_document.restoreLayer(record.viewId, *value, index);
    else if (hasView(m_document, record.viewId))
        m_document.removeLayer(record.viewId, record.id);
    if (m_activeViewId == record.viewId
        && !m_document.view(m_activeViewId).findLayer(activeLayerId()))
        m_activeLayerIds.insert(m_activeViewId, m_document.view(m_activeViewId).defaultLayerId());
    notification.layersChanged = notification.layersChanged || record.viewId == m_activeViewId;
}

void DocumentController::applyViewRecord(const ViewChangeRecord &record, bool after,
    ChangeNotification &notification)
{
    const auto &value = after ? record.after : record.before;
    const int index = after ? record.afterIndex : record.beforeIndex;
    const bool existed = hasView(m_document, record.id);
    ViewId replacement = 0;
    if (!value && m_activeViewId == record.id) {
        const QVector<const ViewDefinition *> views = m_document.views();
        const int replacementIndex = index + 1 < views.size() ? index + 1 : index - 1;
        if (replacementIndex >= 0 && replacementIndex < views.size())
            replacement = views[replacementIndex]->id();
    }
    if (value)
        m_document.applyView(*value, index);
    else
        m_document.removeView(record.id);
    if (value && !existed) {
        m_activeLayerIds.insert(record.id, value->defaultLayerId);
        setActiveViewId(record.id);
    } else if (!value) {
        m_activeLayerIds.remove(record.id);
        if (replacement != 0)
            setActiveViewId(replacement);
    }
    notification.viewsChanged = true;
}

void DocumentController::applyChanges(const ChangeSet &changes, bool after)
{
    ChangeNotification notification;
    applyModelChangeEffects(changes, notification);
    if (after) {
        for (const ViewChangeRecord &record : changes.viewRecords) {
            if (record.after)
                applyViewRecord(record, true, notification);
        }
        for (const LayerChangeRecord &record : changes.layerRecords) {
            if (record.after)
                applyLayerRecord(record, true, notification);
        }
        for (const ElementChangeRecord &record : changes.records)
            applyRecord(record, true, notification);
        for (const ElementViewChangeRecord &record : changes.projectionRecords)
            applyProjectionRecord(record, true, false, notification);
        for (const LayerChangeRecord &record : changes.layerRecords) {
            if (!record.after)
                applyLayerRecord(record, true, notification);
        }
        for (const ViewChangeRecord &record : changes.viewRecords) {
            if (!record.after)
                applyViewRecord(record, true, notification);
        }
    } else {
        for (auto it = changes.viewRecords.rbegin(); it != changes.viewRecords.rend(); ++it) {
            if (it->before)
                applyViewRecord(*it, false, notification);
        }
        for (auto it = changes.layerRecords.rbegin(); it != changes.layerRecords.rend(); ++it) {
            if (it->before)
                applyLayerRecord(*it, false, notification);
        }
        for (auto it = changes.records.rbegin(); it != changes.records.rend(); ++it)
            applyRecord(*it, false, notification);
        for (auto it = changes.projectionRecords.rbegin(); it != changes.projectionRecords.rend(); ++it) {
            const bool preserveDefinition = !it->before && it->after && !commandCreatesElement(changes, it->id);
            applyProjectionRecord(*it, false, preserveDefinition, notification);
        }
        for (auto it = changes.layerRecords.rbegin(); it != changes.layerRecords.rend(); ++it) {
            if (!it->before)
                applyLayerRecord(*it, false, notification);
        }
        for (auto it = changes.viewRecords.rbegin(); it != changes.viewRecords.rend(); ++it) {
            if (!it->before)
                applyViewRecord(*it, false, notification);
        }
    }
    notify(notification);
}

void DocumentController::notify(const qds::core::ChangeNotification &notification)
{
    ChangeNotification targeted = notification;
    if (targeted.viewId == 0)
        targeted.viewId = m_activeViewId;
    emit documentChanged(targeted);
}
