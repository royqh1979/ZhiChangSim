#pragma once

#include <core/Element.h>
#include <core/ElementRange.h>

#include <QString>
#include <unordered_map>
#include <unordered_set>
#include <utility>
#include <QVector>

namespace qds::core {

struct Vec2 {
    double x = 0.0;
    double y = 0.0;

    bool operator==(const Vec2 &other) const { return x == other.x && y == other.y; }
    bool operator!=(const Vec2 &other) const { return !(*this == other); }
    Vec2 operator+(const Vec2 &other) const { return {x + other.x, y + other.y}; }
};

enum class RouteMode {
    Straight,
    Orthogonal,
    Bezier
};

struct RoutePoint {
    Vec2 relative;
    bool automatic = false;

    bool operator==(const RoutePoint &other) const { return relative == other.relative && automatic == other.automatic; }
    bool operator!=(const RoutePoint &other) const { return !(*this == other); }
};

struct Route {
    RouteMode mode = RouteMode::Straight;
    QVector<RoutePoint> controlPoints;
    bool manual = false;
    bool locked = false;

    bool operator==(const Route &other) const
    {
        return mode == other.mode && controlPoints == other.controlPoints && manual == other.manual && locked == other.locked;
    }
    bool operator!=(const Route &other) const { return !(*this == other); }
};

Route defaultConnectorRoute();

using LayerId = quint64;
inline constexpr LayerId kDefaultLayerId = 1;

struct LayerData {
    LayerId id = 0;
    QString name;
    bool visible = true;
    bool selectable = true;
    bool locked = false;

    bool operator==(const LayerData &other) const
    {
        return id == other.id && name == other.name && visible == other.visible
            && selectable == other.selectable && locked == other.locked;
    }
    bool operator!=(const LayerData &other) const { return !(*this == other); }
};

enum class LayerDeletionMode {
    MoveToDefault,
    RemoveProjections
};

struct FontStyle {
    QString family;
    int pointSize = 0;

    bool operator==(const FontStyle &other) const { return family == other.family && pointSize == other.pointSize; }
    bool operator!=(const FontStyle &other) const { return !(*this == other); }
};

class ViewElement : public DocumentElement
{
protected:
    ViewElement(EntityId id, ElementKind kind)
        : DocumentElement(id, kind)
    {
    }
};

enum class ConnectorPolarity {
    None,
    Positive,
    Negative
};

class Connector final : public ViewElement
{
public:
    explicit Connector(EntityId id)
        : ViewElement(id, ElementKind::Connector)
    {
    }

    EntityId from() const { return m_from; }
    EntityId to() const { return m_to; }
    ConnectorPolarity polarity() const { return m_polarity; }
    bool hasDelayMark() const { return m_delayMark; }

private:
    friend class Document;
    void setEndpoints(EntityId from, EntityId to)
    {
        m_from = from;
        m_to = to;
    }

    void setAnnotations(ConnectorPolarity polarity, bool delayMark)
    {
        m_polarity = polarity;
        m_delayMark = delayMark;
    }

    EntityId m_from = 0;
    EntityId m_to = 0;
    ConnectorPolarity m_polarity = ConnectorPolarity::None;
    bool m_delayMark = false;
};

class Cloud final : public ViewElement
{
public:
    explicit Cloud(EntityId id)
        : ViewElement(id, ElementKind::Cloud)
    {
    }
};

class Comment final : public ViewElement
{
public:
    explicit Comment(EntityId id)
        : ViewElement(id, ElementKind::Comment)
    {
    }

    const QString &content() const { return m_content; }

private:
    friend class Document;
    void setContent(QString content) { m_content = std::move(content); }

    QString m_content;
};

enum class LoopKind {
    Generic,
    Reinforcing,
    Balancing
};

enum class LoopDirection {
    Clockwise,
    CounterClockwise
};

class LoopIdentifier final : public ViewElement
{
public:
    explicit LoopIdentifier(EntityId id, LoopKind kind = LoopKind::Generic,
        LoopDirection direction = LoopDirection::Clockwise, QString name = {}, int serial = 1)
        : ViewElement(id, ElementKind::LoopIdentifier)
        , m_loopKind(kind)
        , m_direction(direction)
        , m_name(std::move(name))
        , m_serial(serial)
    {
    }

    LoopKind loopKind() const { return m_loopKind; }
    LoopDirection direction() const { return m_direction; }
    const QString &name() const { return m_name; }
    int serial() const { return m_serial; }

private:
    friend class Document;
    void setData(LoopKind kind, LoopDirection direction, QString name, int serial)
    {
        m_loopKind = kind;
        m_direction = direction;
        m_name = std::move(name);
        m_serial = serial;
    }
    void setSerial(int serial) { m_serial = serial; }

    LoopKind m_loopKind = LoopKind::Generic;
    LoopDirection m_direction = LoopDirection::Clockwise;
    QString m_name;
    int m_serial = 0;
};

class Document;
using ViewRange = ElementRange<ViewElement>;

class DiagramDefinition
{
public:
    explicit DiagramDefinition(const Document &document)
        : m_document(document)
    {
    }

    ViewRange elements() const;
    ElementRange<DocumentElement> projectedElements() const;
    bool isProjected(EntityId id) const;
    Vec2 position(EntityId id) const;
    Route route(EntityId id) const;
    FontStyle fontStyle(EntityId id) const;
    LayerId defaultLayerId() const { return kDefaultLayerId; }
    const QVector<LayerData> &layers() const { return m_layers; }
    const LayerData *findLayer(LayerId id) const;
    int layerIndex(LayerId id) const;
    LayerId layerId(EntityId id) const;
    int layerElementCount(LayerId id) const;
    const std::unordered_map<EntityId, Vec2> &positions() const { return m_positions; }
    const std::unordered_map<EntityId, Route> &routes() const { return m_routes; }
    const std::unordered_map<EntityId, FontStyle> &fontStyles() const { return m_fontStyles; }

private:
    friend class Document;
    const Document &m_document;
    std::unordered_map<EntityId, Vec2> m_positions;
    std::unordered_map<EntityId, Route> m_routes;
    std::unordered_map<EntityId, FontStyle> m_fontStyles;
    std::unordered_map<EntityId, LayerId> m_layerIds;
    std::unordered_set<EntityId> m_projections;
    QVector<LayerData> m_layers {{kDefaultLayerId, QStringLiteral("Default"), true, true, false}};
    LayerId m_nextLayerId = kDefaultLayerId + 1;
};

} // namespace qds::core
