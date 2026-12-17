#include "DocumentController.h"

using namespace qds::core;

namespace {

Vec2 vec(const QPointF &value)
{
    return {value.x(), value.y()};
}

} // namespace

DocumentController::DocumentController(QObject *parent)
    : DocumentEditor(DocumentEditorOptions {true}, parent)
{
}

EntityId DocumentController::createVariable(ElementKind kind, const QPointF &position)
{
    return DocumentEditor::createVariable(kind, vec(position));
}

EntityId DocumentController::createLookup(const QPointF &position)
{
    return DocumentEditor::createLookup(vec(position));
}

EntityId DocumentController::createFlow(EntityId from, EntityId to)
{
    return DocumentEditor::createFlow(from, to);
}

EntityId DocumentController::createFlow(EntityId from, EntityId to,
    std::optional<QPointF> fromPosition, std::optional<QPointF> toPosition)
{
    std::optional<Vec2> source;
    std::optional<Vec2> target;
    if (fromPosition)
        source = vec(*fromPosition);
    if (toPosition)
        target = vec(*toPosition);
    return DocumentEditor::createFlow(from, to, source, target);
}

EntityId DocumentController::createCloud(const QPointF &position)
{
    return DocumentEditor::createCloud(vec(position));
}

EntityId DocumentController::createComment(const QString &text, const QPointF &position)
{
    return DocumentEditor::createComment(text, vec(position));
}

EntityId DocumentController::createLoopIdentifier(LoopKind kind, LoopDirection direction,
    const QString &name, const QPointF &position)
{
    return DocumentEditor::createLoopIdentifier(kind, direction, name, vec(position));
}

EntityId DocumentController::createChart(const ChartDefinition::Data &data, const QPointF &position)
{
    return DocumentEditor::createChart(data, vec(position));
}

bool DocumentController::resizeChart(EntityId id, const ChartDefinition::Data &data, const QPointF &position)
{
    return DocumentEditor::resizeChart(id, data, vec(position));
}

EntityId DocumentController::createSliderGroup(const SliderGroupDefinition::Data &data, const QPointF &position)
{
    return DocumentEditor::createSliderGroup(data, vec(position));
}

bool DocumentController::resizeSliderGroup(EntityId id, const SliderGroupDefinition::Data &data,
    const QPointF &position)
{
    return DocumentEditor::resizeSliderGroup(id, data, vec(position));
}

void DocumentController::setFontStyle(EntityId id, const QFont &font)
{
    const QFont defaultFont;
    const FontStyle style = font.family() == defaultFont.family() && font.pointSize() == defaultFont.pointSize()
        ? FontStyle {} : FontStyle {font.family(), font.pointSize()};
    DocumentEditor::setFontStyle(id, style);
}

void DocumentController::moveElements(const QVector<std::pair<EntityId, QPointF>> &positions)
{
    QVector<std::pair<EntityId, Vec2>> converted;
    converted.reserve(positions.size());
    for (const auto &entry : positions)
        converted.push_back({entry.first, vec(entry.second)});
    DocumentEditor::moveElements(converted);
}

bool DocumentController::addProjection(EntityId id, const QPointF &position)
{
    return DocumentEditor::addProjection(id, vec(position));
}

bool DocumentController::showFlowInCurrentView(EntityId id, const QPointF &center)
{
    return DocumentEditor::showFlowInCurrentView(id, vec(center));
}

QVector<EntityId> DocumentController::pasteClipboard(const ClipboardData &clipboard, const QPointF &offset)
{
    return DocumentEditor::pasteClipboard(clipboard, vec(offset));
}
