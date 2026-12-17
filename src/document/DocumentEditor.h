#pragma once

#include "ProjectionAdditionPlan.h"
#include <core/ChangeSet.h>
#include <core/simulation/EditEffects.h>
#include <io/DocumentFile.h>

#include <QObject>
#include <QHash>
#include <QSet>
#include <QVector>

#include <optional>

struct ClipboardData {
    QVector<qds::core::ElementSnapshot> elements;
    QVector<qds::core::ElementViewSnapshot> projections;

    bool empty() const { return elements.isEmpty() && projections.isEmpty(); }
};

class DocumentEditor;

class DocumentHistory
{
public:
    int count() const;
    int index() const;
    bool canUndo() const;
    bool canRedo() const;
    bool isClean() const;
    QString text(int index) const;

    void undo();
    void redo();
    void clear();
    void setClean();
    void beginMacro(const QString &text);
    void endMacro();

private:
    struct Entry {
        QVector<qds::core::ChangeSet> changes;
        QString text;
    };
    struct Group {
        Entry entry;
        QString text;
    };

    explicit DocumentHistory(DocumentEditor *editor);

    void push(const qds::core::ChangeSet &changes, const QString &text = {});
    void finish(Entry entry);
    void truncateRedo();
    void notifyChanged();

    DocumentEditor *m_editor = nullptr;
    QVector<Entry> m_entries;
    QVector<Group> m_groups;
    int m_index = 0;
    int m_cleanIndex = 0;

    friend class DocumentEditor;
};

struct DocumentEditorOptions {
    bool undoEnabled = true;
};

class DocumentEditor : public QObject
{
    Q_OBJECT

public:
    explicit DocumentEditor(QObject *parent = nullptr);
    explicit DocumentEditor(DocumentEditorOptions options, QObject *parent = nullptr);

    const qds::core::Document &document() const;
    const qds::io::Workspace &workspace() const { return m_workspace; }
    void setWorkspace(const qds::io::Workspace &workspace);
    quint64 definitionRevision() const { return m_definitionRevision; }
    quint64 planRevision() const { return m_planRevision; }
    bool isDirty() const { return m_dirty; }
    const QString &nativePath() const { return m_nativePath; }
    const QByteArray &sourceToken() const { return m_sourceToken; }
    DocumentHistory &undoStack() { return m_undoStack; }
    const DocumentHistory &undoStack() const { return m_undoStack; }
    bool undoEnabled() const { return m_options.undoEnabled; }
    bool canUndo() const;
    bool canRedo() const;
    QString undoText() const;
    QString redoText() const;

    void createBlank();
    bool load(const QString &fileName, QString *errorMessage = nullptr);
    bool importDocument(const QString &fileName, QString *errorMessage = nullptr,
        QVector<qds::core::ModelIssue> *warnings = nullptr);
    bool save(const QString &fileName, const qds::io::Workspace &workspace, QString *errorMessage = nullptr,
        bool overwrite = false);
    bool save(const QString &fileName, QString *errorMessage = nullptr, bool overwrite = false);
    bool exportXmile(const QString &fileName, qds::core::ViewId viewId, QString *errorMessage = nullptr) const;

    qds::core::ViewId activeViewId() const { return m_activeViewId; }
    bool setActiveViewId(qds::core::ViewId id);
    qds::core::ViewId createView(const QString &name = {});
    qds::core::ViewId duplicateView(qds::core::ViewId id);
    bool renameView(qds::core::ViewId id, const QString &name);
    bool moveView(qds::core::ViewId id, int newIndex);
    bool deleteView(qds::core::ViewId id);

    qds::core::EntityId createVariable(qds::core::ElementKind kind, qds::core::Vec2 position = {});
    qds::core::EntityId createLookup(qds::core::Vec2 position = {});
    qds::core::EntityId createFlow(qds::core::EntityId from, qds::core::EntityId to);
    qds::core::EntityId createFlow(qds::core::EntityId from, qds::core::EntityId to,
        std::optional<qds::core::Vec2> fromPosition, std::optional<qds::core::Vec2> toPosition);
    qds::core::EntityId createConnector(qds::core::EntityId from, qds::core::EntityId to,
        qds::core::ConnectorPolarity polarity = qds::core::ConnectorPolarity::None);
    qds::core::EntityId createCloud(qds::core::Vec2 position = {});
    qds::core::EntityId createComment(const QString &text, qds::core::Vec2 position = {});
    qds::core::EntityId createLoopIdentifier(qds::core::LoopKind kind, qds::core::LoopDirection direction,
        const QString &name, qds::core::Vec2 position = {});
    qds::core::EntityId createChart(const qds::core::ChartDefinition::Data &data, qds::core::Vec2 position = {});
    bool setChart(qds::core::EntityId id, const qds::core::ChartDefinition::Data &data);
    bool resizeChart(qds::core::EntityId id, const qds::core::ChartDefinition::Data &data, qds::core::Vec2 position);
    qds::core::EntityId copyChartToLayer(qds::core::EntityId id, qds::core::LayerId layerId);
    qds::core::EntityId createSliderGroup(const qds::core::SliderGroupDefinition::Data &data,
        qds::core::Vec2 position = {});
    bool setSliderGroup(qds::core::EntityId id, const qds::core::SliderGroupDefinition::Data &data);
    bool resizeSliderGroup(qds::core::EntityId id, const qds::core::SliderGroupDefinition::Data &data,
        qds::core::Vec2 position);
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
    qds::core::EntityId putElement(const qds::core::ElementSnapshot &data,
        const QVector<qds::core::ElementViewSnapshot> &projections = {});
    bool putProjection(const qds::core::ElementViewSnapshot &projection);
    bool defineDimension(const QString &displayName, std::size_t size);
    bool defineDimension(const QString &displayName, const QVector<QString> &elements);
    void editWorkspace(const qds::io::Workspace &workspace);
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
    void setFontStyle(qds::core::EntityId id, const qds::core::FontStyle &font);
    void moveElements(const QVector<std::pair<qds::core::EntityId, qds::core::Vec2>> &positions);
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
    bool addProjection(qds::core::EntityId id, qds::core::Vec2 position);
    bool showFlowInCurrentView(qds::core::EntityId id, qds::core::Vec2 center);
    ProjectionAdditionPlan addToViewPlan(qds::core::ViewId targetViewId,
        const QVector<qds::core::EntityId> &ids) const;
    bool addElementsToView(qds::core::ViewId targetViewId, const QVector<qds::core::EntityId> &ids,
        bool cloudConfirmed = false);
    bool canAssociateNewElement(qds::core::EntityId id, const QString &name) const;
    bool associateNewElement(qds::core::EntityId id, const QString &name);
    void replaceDocument(qds::core::Document document);
    void restoreDocument(qds::core::Document document, const qds::io::Workspace &workspace, bool dirty);
    ClipboardData copyElements(const QVector<qds::core::EntityId> &ids) const;
    QVector<qds::core::EntityId> pasteClipboard(const ClipboardData &clipboard, qds::core::Vec2 offset = {});

signals:
    void documentChanged(const qds::core::ChangeNotification &notification);
    void workspaceChanged();
    void dirtyChanged(bool dirty);
    void filePathChanged(const QString &nativePath);
    void activeViewChanged(qds::core::ViewId id);
    void viewDuplicated(qds::core::ViewId source, qds::core::ViewId copy);
    void canUndoChanged(bool available);
    void canRedoChanged(bool available);
    void undoTextChanged(const QString &text);
    void redoTextChanged(const QString &text);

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
        qds::core::Vec2 offset = {});
    bool appendAddedProjection(qds::core::EntityId id, qds::core::Vec2 position,
        qds::core::ChangeSet &changes, QVector<qds::core::EntityId> &added);
    void appendLayerRecord(qds::core::LayerId id, const qds::core::LayerData &before, int beforeIndex,
        qds::core::ChangeSet &changes);
    void pushChanges(const qds::core::ChangeSet &changes, bool alreadyApplied = false, const QString &text = {});
    void applyChanges(const qds::core::ChangeSet &changes, bool after);
    void applyRecord(const qds::core::ElementChangeRecord &record, bool after,
        qds::core::ChangeNotification &notification);
    void applyProjectionRecord(const qds::core::ElementViewChangeRecord &record, bool after,
        bool preserveDefinition, qds::core::ChangeNotification &notification);
    void applyLayerRecord(const qds::core::LayerChangeRecord &record, bool after,
        qds::core::ChangeNotification &notification);
    void applyViewRecord(const qds::core::ViewChangeRecord &record, bool after,
        qds::core::ChangeNotification &notification);
    void applyDocumentRecord(const qds::core::ChangeSet &changes, bool after,
        qds::core::ChangeNotification &notification);
    void applyModelChangeEffects(const qds::core::ChangeSet &changes, qds::core::ChangeNotification &notification);
    void applyModelChangeEffects(const qds::core::SimulationEditEffects &effects,
        qds::core::ChangeNotification &notification);
    void notify(const qds::core::ChangeNotification &notification);
    void setDirty(bool dirty);
    void historyChanged();
    void applyHistory(const QVector<qds::core::ChangeSet> &changes, bool after);
    void replaceState(qds::core::Document document, const qds::io::Workspace &workspace,
        const QString &nativePath, bool dirty);

    qds::core::Document m_document;
    qds::io::Workspace m_workspace;
    DocumentHistory m_undoStack;
    DocumentEditorOptions m_options;
    QSet<qds::core::EntityId> m_newPlaceholders;
    qds::core::ViewId m_activeViewId = qds::core::kDefaultViewId;
    QHash<qds::core::ViewId, qds::core::LayerId> m_activeLayerIds;
    quint64 m_definitionRevision = 0;
    quint64 m_planRevision = 0;
    bool m_dirty = false;
    QString m_nativePath;
    QByteArray m_sourceToken;
    bool m_lastCanUndo = false;
    bool m_lastCanRedo = false;
    QString m_lastUndoText;
    QString m_lastRedoText;

    friend class DocumentHistory;
};
