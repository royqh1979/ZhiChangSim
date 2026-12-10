#include <core/Diagram.h>

#include <core/Document.h>

namespace qds::core {

ViewRange DiagramDefinition::elements() const
{
    return ViewRange(m_document.m_elements, &m_projections);
}

ElementRange<DocumentElement> DiagramDefinition::projectedElements() const
{
    return ElementRange<DocumentElement>(m_document.m_elements, &m_projections);
}

bool DiagramDefinition::isProjected(EntityId id) const
{
    return m_projections.count(id) != 0;
}

Vec2 DiagramDefinition::position(EntityId id) const
{
    const auto it = m_positions.find(id);
    return it == m_positions.end() ? Vec2 {} : it->second;
}

Route DiagramDefinition::route(EntityId id) const
{
    Route result;
    const DocumentElement *element = m_document.find(id);
    if (element && element->kind() == ElementKind::Flow)
        result.mode = RouteMode::Straight;
    const auto it = m_routes.find(id);
    return it == m_routes.end() ? result : it->second;
}

FontStyle DiagramDefinition::fontStyle(EntityId id) const
{
    const auto it = m_fontStyles.find(id);
    return it == m_fontStyles.end() ? FontStyle {} : it->second;
}

const LayerData *DiagramDefinition::findLayer(LayerId id) const
{
    for (const LayerData &layer : m_layers) {
        if (layer.id == id)
            return &layer;
    }
    return nullptr;
}

int DiagramDefinition::layerIndex(LayerId id) const
{
    for (int index = 0; index < m_layers.size(); ++index) {
        if (m_layers[index].id == id)
            return index;
    }
    return -1;
}

LayerId DiagramDefinition::layerId(EntityId id) const
{
    if (!isProjected(id))
        return 0;
    const auto it = m_layerIds.find(id);
    return it == m_layerIds.end() ? kDefaultLayerId : it->second;
}

int DiagramDefinition::layerElementCount(LayerId id) const
{
    int count = 0;
    for (EntityId element : m_projections) {
        if (layerId(element) == id)
            ++count;
    }
    return count;
}

Route defaultConnectorRoute()
{
    Route route;
    route.mode = RouteMode::Bezier;
    route.controlPoints = {{0.5, -50.0, true}};
    return route;
}

} // namespace qds::core
