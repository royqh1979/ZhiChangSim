#include <core/Diagram.h>

#include <core/Document.h>

#include <algorithm>

namespace qds::core {

const LayerData *ViewDefinition::findLayer(LayerId id) const
{
    for (const LayerData &layer : m_layers) {
        if (layer.id == id)
            return &layer;
    }
    return nullptr;
}

int ViewDefinition::layerIndex(LayerId id) const
{
    for (int index = 0; index < m_layers.size(); ++index) {
        if (m_layers[index].id == id)
            return index;
    }
    return -1;
}

bool ViewDefinition::isProjected(EntityId id) const
{
    return m_projections.find(id) != m_projections.end();
}

const ViewProjection *ViewDefinition::projection(EntityId id) const
{
    const auto found = m_projections.find(id);
    return found == m_projections.end() ? nullptr : &found->second;
}

LayerId ViewDefinition::layerId(EntityId id) const
{
    const ViewProjection *value = projection(id);
    return value ? value->layerId : 0;
}

Vec2 ViewDefinition::position(EntityId id) const
{
    const ViewProjection *value = projection(id);
    return value ? value->position : Vec2 {};
}

Route ViewDefinition::route(EntityId id) const
{
    const ViewProjection *value = projection(id);
    if (!value)
        return {};
    return value->route;
}

FontStyle ViewDefinition::fontStyle(EntityId id) const
{
    const ViewProjection *value = projection(id);
    return value ? value->font : FontStyle {};
}

int ViewDefinition::layerElementCount(LayerId id) const
{
    int count = 0;
    for (const auto &entry : m_projections) {
        if (entry.second.layerId == id)
            ++count;
    }
    return count;
}

QVector<const DocumentElement *> ViewDefinition::projectedElements() const
{
    QVector<const DocumentElement *> result;
    for (const auto &entry : m_projections) {
        if (const DocumentElement *element = m_document.find(entry.first))
            result.push_back(element);
    }
    std::sort(result.begin(), result.end(), [](const DocumentElement *left, const DocumentElement *right) {
        return left->id() < right->id();
    });
    return result;
}

QVector<const ViewElement *> ViewDefinition::elements() const
{
    QVector<const ViewElement *> result;
    for (const DocumentElement *element : projectedElements()) {
        if (const auto *view = dynamic_cast<const ViewElement *>(element))
            result.push_back(view);
    }
    return result;
}

Route defaultConnectorRoute()
{
    Route route;
    route.mode = RouteMode::Bezier;
    route.controlPoints = {{0.5, -50.0, true}};
    return route;
}

} // namespace qds::core
