#pragma once

#include <DocumentEditor.h>

#include <QFont>
#include <QPointF>

class DocumentController : public DocumentEditor
{
    Q_OBJECT

public:
    explicit DocumentController(QObject *parent = nullptr);

    qds::core::EntityId createVariable(qds::core::ElementKind kind, const QPointF &position);
    qds::core::EntityId createLookup(const QPointF &position);
    qds::core::EntityId createFlow(qds::core::EntityId from, qds::core::EntityId to);
    qds::core::EntityId createFlow(qds::core::EntityId from, qds::core::EntityId to,
        std::optional<QPointF> fromPosition, std::optional<QPointF> toPosition);
    qds::core::EntityId createCloud(const QPointF &position);
    qds::core::EntityId createComment(const QString &text, const QPointF &position);
    qds::core::EntityId createLoopIdentifier(qds::core::LoopKind kind, qds::core::LoopDirection direction,
        const QString &name, const QPointF &position);
    qds::core::EntityId createChart(const qds::core::ChartDefinition::Data &data, const QPointF &position);
    bool resizeChart(qds::core::EntityId id, const qds::core::ChartDefinition::Data &data, const QPointF &position);
    qds::core::EntityId createSliderGroup(const qds::core::SliderGroupDefinition::Data &data, const QPointF &position);
    bool resizeSliderGroup(qds::core::EntityId id, const qds::core::SliderGroupDefinition::Data &data,
        const QPointF &position);
    void setFontStyle(qds::core::EntityId id, const QFont &font);
    void moveElements(const QVector<std::pair<qds::core::EntityId, QPointF>> &positions);
    bool addProjection(qds::core::EntityId id, const QPointF &position);
    bool showFlowInCurrentView(qds::core::EntityId id, const QPointF &center);
    QVector<qds::core::EntityId> pasteClipboard(const ClipboardData &clipboard, const QPointF &offset = {});
};
