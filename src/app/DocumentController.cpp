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

class MacroCommand : public QUndoCommand
{
public:
    using Apply = std::function<void(bool)>;

    MacroCommand(const Apply &apply, bool alreadyApplied)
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

LayerChangeRecord layerSnapshot(const Document &document, LayerId id)
{
    LayerChangeRecord record;
    record.id = id;
    record.beforeIndex = document.diagram().layerIndex(id);
    if (const LayerData *layer = document.diagram().findLayer(id))
        record.before = *layer;
    return record;
}

ChangeRecord addedRecord(const Document &document, EntityId id)
{
    ChangeRecord record;
    record.id = id;
    record.kind = document.find(id)->kind();
    record.after = document.capture(id);
    return record;
}

ChangeRecord removedRecord(const Document &document, EntityId id)
{
    ChangeRecord record;
    record.id = id;
    record.kind = document.find(id)->kind();
    record.before = document.capture(id);
    return record;
}

QHash<EntityId, ElementData> loopSnapshots(const Document &document)
{
    QHash<EntityId, ElementData> snapshots;
    for (const ViewElement &element : document.diagram().elements()) {
        if (element.kind() == ElementKind::LoopIdentifier)
            snapshots.insert(element.id(), *document.capture(element.id()));
    }
    return snapshots;
}

void appendLoopUpdates(const Document &document, const QHash<EntityId, ElementData> &before, ChangeSet &changes)
{
    for (auto it = before.constBegin(); it != before.constEnd(); ++it) {
        const std::optional<ElementData> after = document.capture(it.key());
        if (!after || *after == it.value())
            continue;
        ChangeRecord record;
        record.id = it.key();
        record.kind = ElementKind::LoopIdentifier;
        record.before = it.value();
        record.after = *after;
        changes.records.push_back(std::move(record));
    }
}

bool diagramChanged(const ElementData &before, const ElementData &after)
{
    return before.kind != after.kind || before.displayName != after.displayName
        || before.content != after.content || before.flowEndpoints != after.flowEndpoints
        || before.loopKind != after.loopKind || before.loopDirection != after.loopDirection
        || before.loopName != after.loopName || before.loopSerial != after.loopSerial
        || before.polarity != after.polarity || before.delayMark != after.delayMark
        || before.from != after.from || before.to != after.to || before.position != after.position
        || before.route != after.route || before.font != after.font
        || before.projected != after.projected || before.layerId != after.layerId;
}

void appendUpdatedNotification(const ChangeRecord &record, ChangeNotification &notification)
{
    notification.updated.push_back(record.id);
    if (record.before && record.after && diagramChanged(*record.before, *record.after))
        notification.diagramUpdated.push_back(record.id);
}

void appendChangeNotification(const ChangeRecord &record, ChangeNotification &notification)
{
    if (!record.after) {
        notification.removed.push_back(record.id);
    } else if (!record.before) {
        notification.added.push_back(record.id);
    } else if (record.before->projected && !record.after->projected) {
        notification.removed.push_back(record.id);
    } else if (!record.before->projected && record.after->projected) {
        notification.added.push_back(record.id);
    } else {
        appendUpdatedNotification(record, notification);
    }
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

enum class SimulationChange {
    None,
    ScalarLiteral,
    Structural
};

bool isScalarLiteralData(const ElementData &data)
{
    return data.kind == ElementKind::Variable && data.dimensions.isEmpty()
        && normalizeIdentifier(data.displayName) != QStringLiteral("noise_seed")
        && isNumericLiteralFormula(analyzeFormula(data.equation));
}

SimulationChange simulationChange(const ChangeRecord &record)
{
    if (record.kind >= ElementKind::Connector)
        return SimulationChange::None;
    if (record.before.has_value() != record.after.has_value())
        return SimulationChange::Structural;
    if (!record.before)
        return SimulationChange::None;
    const ElementData &before = *record.before;
    const ElementData &after = *record.after;
    if (before.kind != after.kind || before.displayName != after.displayName
        || before.dimensions != after.dimensions || before.elementEquations != after.elementEquations
        || before.unit != after.unit || before.initialEquation != after.initialEquation
        || before.flowEndpoints != after.flowEndpoints)
        return SimulationChange::Structural;
    if (before.equation == after.equation)
        return SimulationChange::None;
    return isScalarLiteralData(before) && isScalarLiteralData(after)
        ? SimulationChange::ScalarLiteral : SimulationChange::Structural;
}

SimulationChange combinedSimulationChange(const ChangeSet &changes)
{
    SimulationChange combined = SimulationChange::None;
    for (const ChangeRecord &record : changes.records) {
        const SimulationChange change = simulationChange(record);
        if (change == SimulationChange::Structural)
            return change;
        if (change == SimulationChange::ScalarLiteral)
            combined = change;
    }
    return combined;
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
}

const Document &DocumentController::document() const
{
    return m_document;
}

QUndoStack &DocumentController::undoStack()
{
    return m_undoStack;
}

bool DocumentController::assignActiveLayer(EntityId id)
{
    return id != 0 && m_document.setElementLayer(id, m_activeLayerId);
}

EntityId DocumentController::createVariable(ElementKind kind, const QPointF &position)
{
    if (!canCreateInActiveLayer())
        return 0;
    const EntityId id = m_document.createVariable(kind, vec(position));
    if (id != 0 && assignActiveLayer(id)) {
        m_newPlaceholders.insert(id);
        pushChanges(ChangeSet {{addedRecord(m_document, id)}}, true);
        return id;
    }
    return 0;
}

EntityId DocumentController::createLookup(const QPointF &position)
{
    if (!canCreateInActiveLayer())
        return 0;
    const EntityId id = m_document.createLookup(vec(position));
    if (id != 0 && assignActiveLayer(id)) {
        m_newPlaceholders.insert(id);
        pushChanges(ChangeSet {{addedRecord(m_document, id)}}, true);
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
        from = m_document.createCloud(vec(*fromPosition));
        if (from == 0)
            return 0;
        createdFrom = from;
        assignActiveLayer(from);
        changes.records.push_back(addedRecord(m_document, from));
    }
    if (to == 0) {
        to = m_document.createCloud(vec(*toPosition));
        if (to == 0) {
            if (createdFrom != 0)
                m_document.remove(createdFrom);
            return 0;
        }
        createdTo = to;
        assignActiveLayer(to);
        changes.records.push_back(addedRecord(m_document, to));
    }
    const EntityId id = m_document.createFlow(from, to);
    if (id == 0) {
        if (createdFrom != 0)
            m_document.remove(createdFrom);
        if (createdTo != 0)
            m_document.remove(createdTo);
        return 0;
    }
    changes.records.push_back(addedRecord(m_document, id));
    assignActiveLayer(id);
    changes.records.back().after = m_document.capture(id);
    appendAutomaticConnectors({id}, changes);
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
        ChangeRecord record;
        record.id = existing;
        record.kind = ElementKind::Connector;
        record.before = m_document.capture(existing);
        if (!m_document.diagram().isProjected(existing))
            m_document.addProjection(existing, {}, m_activeLayerId);
        const auto *connector = dynamic_cast<const Connector *>(m_document.find(existing));
        if (connector && connector->polarity() != polarity)
            m_document.setConnectorAnnotations(existing, polarity, connector->hasDelayMark());
        record.after = m_document.capture(existing);
        if (record.before && record.after && *record.before != *record.after) {
            changes.records.push_back(std::move(record));
            pushChanges(changes, true);
        }
        return existing;
    }
    const EntityId id = m_document.createConnector(from, to, polarity);
    if (id != 0 && assignActiveLayer(id))
        pushChanges(ChangeSet {{addedRecord(m_document, id)}}, true);
    return id;
}

EntityId DocumentController::createCloud(const QPointF &position)
{
    if (!canCreateInActiveLayer())
        return 0;
    const EntityId id = m_document.createCloud(vec(position));
    if (id != 0 && assignActiveLayer(id))
        pushChanges(ChangeSet {{addedRecord(m_document, id)}}, true);
    return id;
}

EntityId DocumentController::createComment(const QString &text, const QPointF &position)
{
    if (!canCreateInActiveLayer())
        return 0;
    const EntityId id = m_document.createComment(text, vec(position));
    if (id != 0 && assignActiveLayer(id))
        pushChanges(ChangeSet {{addedRecord(m_document, id)}}, true);
    return id;
}

EntityId DocumentController::createLoopIdentifier(
    LoopKind kind, LoopDirection direction, const QString &name, const QPointF &position)
{
    if (!canCreateInActiveLayer())
        return 0;
    const EntityId id = m_document.createLoopIdentifier(kind, direction, name, vec(position));
    if (id != 0 && assignActiveLayer(id))
        pushChanges(ChangeSet {{addedRecord(m_document, id)}}, true);
    return id;
}

void DocumentController::removeElements(const QVector<EntityId> &ids)
{
    const QHash<EntityId, ElementData> loopsBefore = loopSnapshots(m_document);
    ChangeSet changes;
    std::unordered_set<EntityId> included;
    for (EntityId id : ids) {
        for (EntityId affected : m_document.cascade(id)) {
            if (included.insert(affected).second)
                changes.records.push_back(removedRecord(m_document, affected));
        }
    }
    std::stable_sort(changes.records.begin(), changes.records.end(), [](const ChangeRecord &left, const ChangeRecord &right) {
        return removalRank(left.kind) < removalRank(right.kind);
    });
    for (EntityId id : ids)
        m_document.remove(id);
    appendLoopUpdates(m_document, loopsBefore, changes);
    if (!changes.records.empty())
        pushChanges(changes, true);
}

bool DocumentController::renameElement(EntityId id, const QString &name)
{
    if (!m_document.find(id))
        return false;
    ChangeRecord record;
    record.id = id;
    record.kind = m_document.find(id)->kind();
    record.before = m_document.capture(id);
    if (!m_document.rename(id, name))
        return false;
    m_newPlaceholders.remove(id);
    record.after = m_document.capture(id);
    if (*record.before == *record.after)
        return true;
    pushChanges(ChangeSet {{std::move(record)}}, true);
    return true;
}

void DocumentController::setEquation(EntityId id, const QString &equation)
{
    if (!m_document.find(id))
        return;
    ChangeRecord record;
    record.id = id;
    record.kind = m_document.find(id)->kind();
    record.before = m_document.capture(id);
    if (!m_document.setEquation(id, equation))
        return;
    m_newPlaceholders.remove(id);
    record.after = m_document.capture(id);
    pushChanges(ChangeSet {{std::move(record)}}, true);
}

bool DocumentController::setScalarLiteralValue(EntityId id, double value)
{
    if (!std::isfinite(value) || !m_document.isScalarLiteralVariable(id))
        return false;
    setEquation(id, QString::number(value, 'g', 17));
    return true;
}

void DocumentController::setInitialEquation(EntityId id, const QString &equation)
{
    if (!m_document.find(id))
        return;
    ChangeRecord record;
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
    ChangeRecord record;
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
    ChangeRecord record;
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
    ChangeRecord record;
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
    const QHash<EntityId, ElementData> before = loopSnapshots(m_document);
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
    ChangeRecord record;
    record.id = id;
    record.kind = m_document.find(id)->kind();
    record.before = m_document.capture(id);
    if (!m_document.setLookup(id, lookup))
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
    ChangeRecord record;
    record.id = id;
    record.kind = m_document.find(id)->kind();
    record.before = m_document.capture(id);
    if (!m_document.setDataDefinition(id, equation, mode, series))
        return false;
    record.after = m_document.capture(id);
    pushChanges(ChangeSet {{std::move(record)}}, true);
    return true;
}

bool DocumentController::applyDefinition(const ElementData &data)
{
    const DocumentElement *element = m_document.find(data.id);
    if (!element)
        return false;
    ChangeRecord record;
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
    auto *command = new MacroCommand([this, signature, macro](bool after) {
        if (after)
            m_document.defineMacro(macro);
        else
            m_document.removeMacro(signature);
        notifyMacroChange();
    }, true);
    command->setText(tr("Define macro"));
    m_undoStack.push(command);
    notifyMacroChange();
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
    auto *command = new MacroCommand([this, signature, updated, macro, previous](bool after) {
        if (after)
            m_document.updateMacro(signature, macro);
        else
            m_document.updateMacro(updated, previous);
        notifyMacroChange();
    }, true);
    command->setText(tr("Edit macro"));
    m_undoStack.push(command);
    notifyMacroChange();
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
    auto *command = new MacroCommand([this, signature, macro](bool after) {
        if (after)
            m_document.removeMacro(signature);
        else
            m_document.defineMacro(macro);
        notifyMacroChange();
    }, true);
    command->setText(tr("Remove macro"));
    m_undoStack.push(command);
    notifyMacroChange();
    return true;
}

void DocumentController::notifyMacroChange()
{
    ++m_simulationRevision;
    ++m_compilationRevision;
    notify(ChangeNotification {});
}

bool DocumentController::setSimulationRange(EntityId id, const std::optional<SimulationRange> &range)
{
    if (!m_document.find(id))
        return false;
    ChangeRecord record;
    record.id = id;
    record.kind = m_document.find(id)->kind();
    record.before = m_document.capture(id);
    if (!m_document.setSimulationRange(id, range))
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
            ++m_simulationRevision;
            ++m_compilationRevision;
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
    ChangeRecord record;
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
    if (!m_document.find(id) || m_document.diagram().fontStyle(id) == style)
        return;
    ChangeRecord record;
    record.id = id;
    record.kind = m_document.find(id)->kind();
    record.before = m_document.capture(id);
    if (!m_document.setFontStyle(id, style))
        return;
    record.after = m_document.capture(id);
    pushChanges(ChangeSet {{std::move(record)}}, true);
}

void DocumentController::moveElements(const QVector<std::pair<EntityId, QPointF>> &positions)
{
    ChangeSet changes;
    for (const auto &entry : positions) {
        if (!m_document.find(entry.first))
            continue;
        const QPointF current = point(m_document.diagram().position(entry.first));
        if (current == entry.second)
            continue;
        ChangeRecord record;
        record.id = entry.first;
        record.kind = m_document.find(entry.first)->kind();
        record.before = m_document.capture(entry.first);
        m_document.setPosition(entry.first, vec(entry.second));
        record.after = m_document.capture(entry.first);
        changes.records.push_back(std::move(record));
    }
    if (!changes.records.empty())
        pushChanges(changes, true);
}

bool DocumentController::reconnectFlow(EntityId id, EntityId from, EntityId to)
{
    const Flow *flow = dynamic_cast<const Flow *>(m_document.find(id));
    if (!flow)
        return false;
    if (flow->endpoints().from == from && flow->endpoints().to == to)
        return true;
    ChangeRecord record;
    record.id = id;
    record.kind = ElementKind::Flow;
    record.before = m_document.capture(id);
    if (!m_document.reconnectFlow(id, from, to))
        return false;
    record.after = m_document.capture(id);
    pushChanges(ChangeSet {{std::move(record)}}, true);
    return true;
}

bool DocumentController::reconnectConnector(EntityId id, EntityId from, EntityId to)
{
    const Connector *connector = dynamic_cast<const Connector *>(m_document.find(id));
    if (!connector)
        return false;
    if (connector->from() == from && connector->to() == to)
        return true;
    ChangeRecord record;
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
    ChangeRecord record;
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
    if (!m_document.find(id) || m_document.diagram().route(id) == route)
        return;
    ChangeRecord record;
    record.id = id;
    record.kind = m_document.find(id)->kind();
    record.before = m_document.capture(id);
    if (!m_document.setRoute(id, route))
        return;
    record.after = m_document.capture(id);
    pushChanges(ChangeSet {{std::move(record)}}, true);
}

bool DocumentController::setActiveLayerId(LayerId id)
{
    if (!m_document.diagram().findLayer(id))
        return false;
    m_activeLayerId = id;
    return true;
}

bool DocumentController::canCreateInActiveLayer() const
{
    const LayerData *layer = m_document.diagram().findLayer(m_activeLayerId);
    return layer && layer->visible && !layer->locked;
}

bool DocumentController::canEditFromCanvas(EntityId id) const
{
    const LayerData *layer = m_document.diagram().findLayer(m_document.diagram().layerId(id));
    return m_document.diagram().isProjected(id) && layer && !layer->locked;
}

LayerId DocumentController::createLayer(const QString &name)
{
    QString candidate = name.trimmed();
    if (candidate.isEmpty()) {
        for (int suffix = 1;; ++suffix) {
            candidate = QStringLiteral("Layer %1").arg(suffix);
            bool used = false;
            for (const LayerData &layer : m_document.diagram().layers()) {
                if (layer.name.compare(candidate, Qt::CaseInsensitive) == 0)
                    used = true;
            }
            if (!used)
                break;
        }
    }
    const LayerId id = m_document.createLayer(candidate);
    if (id == 0)
        return 0;
    LayerChangeRecord record;
    record.id = id;
    record.after = *m_document.diagram().findLayer(id);
    record.afterIndex = m_document.diagram().layerIndex(id);
    pushChanges(ChangeSet {{}, {record}}, true);
    return id;
}

bool DocumentController::renameLayer(LayerId id, const QString &name)
{
    LayerChangeRecord record = layerSnapshot(m_document, id);
    if (!record.before || !m_document.renameLayer(id, name))
        return false;
    record.after = *m_document.diagram().findLayer(id);
    record.afterIndex = m_document.diagram().layerIndex(id);
    if (*record.before == *record.after)
        return true;
    pushChanges(ChangeSet {{}, {record}}, true);
    return true;
}

bool DocumentController::setLayerState(LayerId id, bool visible, bool selectable, bool locked)
{
    LayerChangeRecord record = layerSnapshot(m_document, id);
    if (!record.before || !m_document.setLayerState(id, visible, selectable, locked))
        return false;
    record.after = *m_document.diagram().findLayer(id);
    record.afterIndex = m_document.diagram().layerIndex(id);
    if (*record.before == *record.after)
        return true;
    pushChanges(ChangeSet {{}, {record}}, true);
    return true;
}

bool DocumentController::moveLayer(LayerId id, int newIndex)
{
    LayerChangeRecord record = layerSnapshot(m_document, id);
    if (!record.before || !m_document.moveLayer(id, newIndex))
        return false;
    record.after = record.before;
    record.afterIndex = newIndex;
    pushChanges(ChangeSet {{}, {record}}, true);
    return true;
}

bool DocumentController::reorderLayers(const QVector<LayerId> &orderedIds)
{
    const auto &layers = m_document.diagram().layers();
    if (orderedIds.size() != layers.size())
        return false;
    QSet<LayerId> unique;
    bool unchanged = true;
    for (int index = 0; index < orderedIds.size(); ++index) {
        if (!m_document.diagram().findLayer(orderedIds[index]) || unique.contains(orderedIds[index]))
            return false;
        unique.insert(orderedIds[index]);
        unchanged = unchanged && layers[index].id == orderedIds[index];
    }
    if (unchanged)
        return true;

    ChangeSet changes;
    for (const LayerData &layer : layers) {
        LayerChangeRecord record;
        record.id = layer.id;
        record.before = layer;
        record.beforeIndex = m_document.diagram().layerIndex(layer.id);
        changes.layerRecords.push_back(std::move(record));
    }
    for (int index = 0; index < orderedIds.size(); ++index)
        m_document.moveLayer(orderedIds[index], index);
    for (LayerChangeRecord &record : changes.layerRecords) {
        record.after = *m_document.diagram().findLayer(record.id);
        record.afterIndex = m_document.diagram().layerIndex(record.id);
    }
    pushChanges(changes, true);
    return true;
}

void DocumentController::appendLayerRecord(LayerId id, const LayerData &before, int beforeIndex,
    ChangeSet &changes)
{
    LayerChangeRecord record;
    record.id = id;
    record.before = before;
    record.beforeIndex = beforeIndex;
    record.afterIndex = -1;
    changes.layerRecords.push_back(std::move(record));
}

void DocumentController::appendProjectionRemoval(const QVector<EntityId> &ids, ChangeSet &changes)
{
    const QHash<EntityId, ElementData> loopsBefore = loopSnapshots(m_document);
    const QVector<EntityId> affected = m_document.projectionCascade(ids);
    QHash<EntityId, ElementData> before;
    for (EntityId id : affected)
        before.insert(id, *m_document.capture(id));
    for (EntityId id : affected) {
        if (!m_document.find(id) || !m_document.diagram().isProjected(id))
            continue;
        m_document.removeProjection(id);
        m_newPlaceholders.remove(id);
    }
    for (EntityId id : affected) {
        ChangeRecord record;
        record.id = id;
        record.kind = before[id].kind;
        record.before = before[id];
        record.after = m_document.capture(id);
        changes.records.push_back(std::move(record));
    }
    appendLoopUpdates(m_document, loopsBefore, changes);
}

void DocumentController::removeProjections(const QVector<EntityId> &ids)
{
    const QSet<EntityId> explicitIds(ids.begin(), ids.end());
    const QVector<EntityId> affected = m_document.projectionCascade(ids);
    for (EntityId id : affected) {
        if (!explicitIds.contains(id) && !canEditFromCanvas(id))
            return;
    }
    ChangeSet changes;
    appendProjectionRemoval(ids, changes);
    if (!changes.records.isEmpty())
        pushChanges(changes, true);
}

bool DocumentController::deleteLayer(LayerId id, LayerDeletionMode mode)
{
    if (id == kDefaultLayerId)
        return false;
    const LayerChangeRecord before = layerSnapshot(m_document, id);
    if (!before.before)
        return false;
    QVector<EntityId> elements;
    for (const DocumentElement &element : m_document.diagram().projectedElements()) {
        if (m_document.diagram().layerId(element.id()) == id)
            elements.push_back(element.id());
    }
    ChangeSet changes;
    if (mode == LayerDeletionMode::RemoveProjections) {
        const QSet<EntityId> explicitIds(elements.begin(), elements.end());
        const QVector<EntityId> affected = m_document.projectionCascade(elements);
        for (EntityId element : affected) {
            if (!explicitIds.contains(element) && !canEditFromCanvas(element))
                return false;
        }
        appendProjectionRemoval(elements, changes);
    } else {
        for (EntityId element : elements) {
            ChangeRecord record;
            record.id = element;
            record.kind = m_document.find(element)->kind();
            record.before = m_document.capture(element);
            m_document.setElementLayer(element, kDefaultLayerId);
            record.after = m_document.capture(element);
            changes.records.push_back(std::move(record));
        }
    }
    appendLayerRecord(id, *before.before, before.beforeIndex, changes);
    if (!m_document.removeLayer(id))
        return false;
    if (m_activeLayerId == id)
        m_activeLayerId = kDefaultLayerId;
    pushChanges(changes, true);
    return true;
}

void DocumentController::setElementsLayer(const QVector<EntityId> &ids, LayerId layerId)
{
    const LayerData *target = m_document.diagram().findLayer(layerId);
    if (!target || target->locked)
        return;
    ChangeSet changes;
    for (EntityId id : ids) {
        if (!canEditFromCanvas(id) || m_document.diagram().layerId(id) == layerId)
            continue;
        ChangeRecord record;
        record.id = id;
        record.kind = m_document.find(id)->kind();
        record.before = m_document.capture(id);
        m_document.setElementLayer(id, layerId);
        record.after = m_document.capture(id);
        changes.records.push_back(std::move(record));
    }
    if (!changes.records.isEmpty())
        pushChanges(changes, true);
}

void DocumentController::appendAutomaticConnectors(const QVector<EntityId> &ids, ChangeSet &changes)
{
    const QSet<EntityId> added(ids.begin(), ids.end());
    QVector<EntityId> connectors;
    for (const DocumentElement &element : m_document.elements()) {
        if (element.kind() != ElementKind::Connector || m_document.diagram().isProjected(element.id()))
            continue;
        const Connector &connector = static_cast<const Connector &>(element);
        if ((!added.contains(connector.from()) && !added.contains(connector.to()))
            || !m_document.diagram().isProjected(connector.from())
            || !m_document.diagram().isProjected(connector.to()))
            continue;
        connectors.push_back(element.id());
    }
    std::sort(connectors.begin(), connectors.end());
    for (EntityId id : connectors) {
        ChangeRecord record;
        record.id = id;
        record.kind = ElementKind::Connector;
        record.before = m_document.capture(id);
        m_document.addProjection(id, {}, m_activeLayerId);
        record.after = m_document.capture(id);
        changes.records.push_back(std::move(record));
    }
}

bool DocumentController::appendAddedProjection(EntityId id, const QPointF &position,
    ChangeSet &changes, QVector<EntityId> &added)
{
    if (!m_document.find(id) || m_document.diagram().isProjected(id))
        return false;
    ChangeRecord record;
    record.id = id;
    record.kind = m_document.find(id)->kind();
    record.before = m_document.capture(id);
    if (!m_document.addProjection(id, vec(position), m_activeLayerId))
        return false;
    record.after = m_document.capture(id);
    changes.records.push_back(std::move(record));
    added.push_back(id);
    return true;
}

bool DocumentController::addProjection(EntityId id, const QPointF &position)
{
    if (!m_document.find(id) || m_document.diagram().isProjected(id) || !canCreateInActiveLayer())
        return false;
    QVector<EntityId> added;
    ChangeSet changes;
    if (const auto *flow = dynamic_cast<const Flow *>(m_document.find(id))) {
        for (EntityId endpoint : {flow->endpoints().from, flow->endpoints().to}) {
            if (!m_document.diagram().isProjected(endpoint))
                appendAddedProjection(endpoint, position, changes, added);
        }
    }
    if (!appendAddedProjection(id, position, changes, added))
        return false;
    appendAutomaticConnectors(added, changes);
    pushChanges(changes, true);
    return true;
}

bool DocumentController::canAssociateNewElement(EntityId id, const QString &name) const
{
    if (!m_newPlaceholders.contains(id) || !m_document.find(id))
        return false;
    const ModelElement *existing = m_document.findByName(name);
    return existing && existing->id() != id && !m_document.diagram().isProjected(existing->id());
}

bool DocumentController::associateNewElement(EntityId id, const QString &name)
{
    if (!canAssociateNewElement(id, name))
        return false;
    const ModelElement *existingModel = m_document.findByName(name);
    const EntityId existing = existingModel->id();
    const ElementData placeholder = *m_document.capture(id);
    ChangeSet changes;
    ChangeRecord removed;
    removed.id = id;
    removed.kind = placeholder.kind;
    removed.before = placeholder;
    m_document.remove(id);
    changes.records.push_back(std::move(removed));

    ChangeRecord added;
    added.id = existing;
    added.kind = existingModel->kind();
    added.before = m_document.capture(existing);
    m_document.addProjection(existing, placeholder.position, placeholder.layerId);
    added.after = m_document.capture(existing);
    changes.records.push_back(std::move(added));
    appendAutomaticConnectors({existing}, changes);
    m_newPlaceholders.remove(id);
    pushChanges(changes, true);
    return true;
}

void DocumentController::replaceDocument(Document document)
{
    m_document = std::move(document);
    m_newPlaceholders.clear();
    m_activeLayerId = kDefaultLayerId;
    ++m_simulationRevision;
    ++m_compilationRevision;
    m_undoStack.clear();
    ChangeNotification notification;
    notification.documentReset = true;
    notify(notification);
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
    ChangeSet changes;
    QVector<EntityId> created;
    std::unordered_map<EntityId, EntityId> idMap;
    for (int pass = 0; pass < 3; ++pass) {
        for (const ElementData &source : clipboard.elements) {
            const bool routed = source.kind == ElementKind::Flow || source.kind == ElementKind::Connector;
            if ((pass == 0 && routed) || (pass == 1 && source.kind != ElementKind::Flow)
                || (pass == 2 && source.kind != ElementKind::Connector))
                continue;
            EntityId id = 0;
            if (source.kind == ElementKind::Flow) {
                if (!idMap.count(source.flowEndpoints.from) || !idMap.count(source.flowEndpoints.to))
                    continue;
                id = m_document.createFlow(idMap[source.flowEndpoints.from], idMap[source.flowEndpoints.to]);
            } else if (source.kind == ElementKind::Connector) {
                if (!idMap.count(source.from) || !idMap.count(source.to))
                    continue;
                id = m_document.createConnector(idMap[source.from], idMap[source.to]);
            } else if (source.kind == ElementKind::Cloud) {
                id = m_document.createCloud(source.position + Vec2({offset.x(), offset.y()}));
            } else if (source.kind == ElementKind::Comment) {
                id = m_document.createComment(source.content, source.position + Vec2({offset.x(), offset.y()}));
            } else if (source.kind == ElementKind::LoopIdentifier) {
                id = m_document.createLoopIdentifier(source.loopKind, source.loopDirection, source.loopName,
                    source.position + Vec2({offset.x(), offset.y()}));
            } else if (source.kind == ElementKind::Lookup) {
                id = m_document.createLookup(source.position + Vec2({offset.x(), offset.y()}));
            } else {
                id = m_document.createVariable(source.kind, source.position + Vec2({offset.x(), offset.y()}));
            }
            if (id == 0) {
                rollbackCreated(created);
                return {};
            }
            ElementData target = source;
            target.id = id;
            target.projected = true;
            target.layerId = m_activeLayerId;
            target.position = source.position + Vec2({offset.x(), offset.y()});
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
            if (!m_document.apply(target)) {
                rollbackCreated(created);
                return {};
            }
            idMap[source.id] = id;
            created.push_back(id);
            changes.records.push_back(addedRecord(m_document, id));
        }
    }
    if (!changes.records.empty())
        pushChanges(changes, true);
    return created;
}

void DocumentController::updateSimulationRevisions(const ChangeSet &changes)
{
    const SimulationChange change = combinedSimulationChange(changes);
    if (change == SimulationChange::None)
        return;
    ++m_simulationRevision;
    if (change == SimulationChange::Structural)
        ++m_compilationRevision;
}

void DocumentController::pushChanges(const ChangeSet &changes, bool alreadyApplied)
{
    updateSimulationRevisions(changes);
    m_undoStack.push(new ChangeCommand(
        [this](const ChangeSet &value, bool after) {
            applyChanges(value, after);
        },
        changes,
        alreadyApplied));
    if (alreadyApplied) {
        ChangeNotification notification;
        notification.layersChanged = !changes.layerRecords.isEmpty();
        for (const ChangeRecord &record : changes.records)
            appendChangeNotification(record, notification);
        notify(notification);
    }
}

void DocumentController::applyRecord(const ChangeRecord &record, bool after, ChangeNotification &notification)
{
    const auto &value = after ? record.after : record.before;
    if (value) {
        const bool existed = m_document.find(record.id) != nullptr;
        if (m_document.apply(*value)) {
            if (existed)
                appendChangeNotification(record, notification);
            else if (value->projected)
                notification.added.push_back(record.id);
        }
    } else {
        m_document.remove(record.id);
        notification.removed.push_back(record.id);
    }
}

void DocumentController::applyLayerRecord(const LayerChangeRecord &record, bool after,
    ChangeNotification &notification)
{
    const auto &value = after ? record.after : record.before;
    const int index = after ? record.afterIndex : record.beforeIndex;
    if (value)
        m_document.restoreLayer(*value, index);
    else
        m_document.removeLayer(record.id);
    if (!m_document.diagram().findLayer(m_activeLayerId))
        m_activeLayerId = kDefaultLayerId;
    notification.layersChanged = true;
}

void DocumentController::applyChanges(const ChangeSet &changes, bool after)
{
    updateSimulationRevisions(changes);
    ChangeNotification notification;
    if (after) {
        for (const LayerChangeRecord &record : changes.layerRecords) {
            if (record.after)
                applyLayerRecord(record, true, notification);
        }
        for (const ChangeRecord &record : changes.records)
            applyRecord(record, true, notification);
        for (const LayerChangeRecord &record : changes.layerRecords) {
            if (!record.after)
                applyLayerRecord(record, true, notification);
        }
    } else {
        for (auto it = changes.layerRecords.rbegin(); it != changes.layerRecords.rend(); ++it) {
            if (it->before)
                applyLayerRecord(*it, false, notification);
        }
        for (auto it = changes.records.rbegin(); it != changes.records.rend(); ++it)
            applyRecord(*it, false, notification);
        for (auto it = changes.layerRecords.rbegin(); it != changes.layerRecords.rend(); ++it) {
            if (!it->before)
                applyLayerRecord(*it, false, notification);
        }
    }
    notify(notification);
}

void DocumentController::notify(const ChangeNotification &notification)
{
    emit documentChanged(notification);
}
