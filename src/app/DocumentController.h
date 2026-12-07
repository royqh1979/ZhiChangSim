#pragma once

#include <core/ChangeSet.h>
#include <core/Document.h>

#include <QObject>
#include <QPointF>
#include <QUndoStack>

#include <optional>
#include <QVector>

struct ClipboardData {
    QVector<qds::core::ElementData> elements;

    bool empty() const { return elements.empty(); }
};

class QFont;

class DocumentController : public QObject
{
    Q_OBJECT

public:
    explicit DocumentController(QObject *parent = nullptr);

    const qds::core::Document &document() const;
    quint64 simulationRevision() const { return m_simulationRevision; }
    quint64 compilationRevision() const { return m_compilationRevision; }
    QUndoStack &undoStack();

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
    void removeElements(const QVector<qds::core::EntityId> &ids);
    bool renameElement(qds::core::EntityId id, const QString &name);
    void setEquation(qds::core::EntityId id, const QString &equation);
    bool setScalarLiteralValue(qds::core::EntityId id, double value);
    void setInitialEquation(qds::core::EntityId id, const QString &equation);
    void setUnit(qds::core::EntityId id, const QString &unit);
    void setComment(qds::core::EntityId id, const QString &comment);
    void setCommentContent(qds::core::EntityId id, const QString &content);
    bool setLoopIdentifier(qds::core::EntityId id, qds::core::LoopKind kind,
        qds::core::LoopDirection direction, const QString &name);
    bool setLookup(qds::core::EntityId id, const std::optional<qds::core::LookupDefinition> &lookup);
    bool setDataDefinition(qds::core::EntityId id, const QString &equation,
        qds::core::DataInterpolationMode mode, const qds::core::DataSeries &series);
    bool applyDefinition(const qds::core::ElementData &data);
    bool defineMacro(const qds::core::MacroDefinitionData &macro);
    bool setMacro(const qds::core::MacroSignature &signature, const qds::core::MacroDefinitionData &macro);
    bool removeMacro(const qds::core::MacroSignature &signature);
    bool setSimulationRange(qds::core::EntityId id, const std::optional<qds::core::SimulationRange> &range);
    bool setSimulationSettings(const qds::core::SimulationSettings &settings);
    bool setNoiseSeed(std::optional<quint32> seed);
    void setFontStyle(qds::core::EntityId id, const QFont &font);
    void moveElements(const QVector<std::pair<qds::core::EntityId, QPointF>> &positions);
    bool reconnectFlow(qds::core::EntityId id, qds::core::EntityId from, qds::core::EntityId to);
    bool reconnectConnector(qds::core::EntityId id, qds::core::EntityId from, qds::core::EntityId to);
    bool setConnectorAnnotations(qds::core::EntityId id, qds::core::ConnectorPolarity polarity, bool delayMark);
    void setRoute(qds::core::EntityId id, const qds::core::Route &route);
    void setHideLevel(const QVector<qds::core::EntityId> &ids, quint8 level, bool exactLevel);
    void setHideLevelExact(const QVector<qds::core::EntityId> &ids, bool exactLevel);
    void replaceDocument(qds::core::Document document);
    ClipboardData copyElements(const QVector<qds::core::EntityId> &ids) const;
    QVector<qds::core::EntityId> pasteClipboard(const ClipboardData &clipboard, const QPointF &offset);

signals:
    void documentChanged(const qds::core::ChangeNotification &notification);

private:
    void rollbackCreated(const QVector<qds::core::EntityId> &created);
    void pushChanges(const qds::core::ChangeSet &changes, bool alreadyApplied = false);
    void applyChanges(const qds::core::ChangeSet &changes, bool after);
    void applyRecord(const qds::core::ChangeRecord &record, bool after, qds::core::ChangeNotification &notification);
    void updateSimulationRevisions(const qds::core::ChangeSet &changes);
    void notifyMacroChange();
    void notify(const qds::core::ChangeNotification &notification);

    qds::core::Document m_document;
    QUndoStack m_undoStack;
    quint64 m_simulationRevision = 0;
    quint64 m_compilationRevision = 0;
};
