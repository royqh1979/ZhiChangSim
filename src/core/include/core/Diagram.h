#pragma once

#include <core/Element.h>

#include <QString>
#include <QVector>
#include <optional>
#include <unordered_map>
#include <utility>

namespace qds::core {

struct Vec2 {
    double x = 0.0;
    double y = 0.0;

    bool operator==(const Vec2 &other) const { return x == other.x && y == other.y; }
    bool operator!=(const Vec2 &other) const { return !(*this == other); }
    Vec2 operator+(const Vec2 &other) const { return {x + other.x, y + other.y}; }
};

enum class RouteMode { Straight, Orthogonal, Bezier };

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
        return mode == other.mode && controlPoints == other.controlPoints
            && manual == other.manual && locked == other.locked;
    }
    bool operator!=(const Route &other) const { return !(*this == other); }
};

Route defaultConnectorRoute();

using ViewId = quint64;
inline constexpr ViewId kDefaultViewId = 1;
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

enum class LayerDeletionMode { MoveToDefault, RemoveProjections };

struct FontStyle {
    QString family;
    int pointSize = 0;

    bool operator==(const FontStyle &other) const { return family == other.family && pointSize == other.pointSize; }
    bool operator!=(const FontStyle &other) const { return !(*this == other); }
};

struct ViewProjection {
    Vec2 position;
    Route route;
    FontStyle font;
    LayerId layerId = 0;

    bool operator==(const ViewProjection &other) const
    {
        return position == other.position && route == other.route && font == other.font && layerId == other.layerId;
    }
    bool operator!=(const ViewProjection &other) const { return !(*this == other); }
};

struct ElementViewSnapshot {
    ViewId viewId = 0;
    EntityId elementId = 0;
    ViewProjection projection;

    bool operator==(const ElementViewSnapshot &other) const
    {
        return viewId == other.viewId && elementId == other.elementId && projection == other.projection;
    }
    bool operator!=(const ElementViewSnapshot &other) const { return !(*this == other); }
};

class ViewElement : public DocumentElement
{
protected:
    ViewElement(EntityId id, ElementKind kind)
        : DocumentElement(id, kind)
    {
    }
};

enum class ConnectorPolarity { None, Positive, Negative };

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
    void setEndpoints(EntityId from, EntityId to) { m_from = from; m_to = to; }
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

enum class LoopKind { Generic, Reinforcing, Balancing };
enum class LoopDirection { Clockwise, CounterClockwise };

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

class ChartDefinition final : public ViewElement
{
public:
    struct AxisRange {
        double minimum = 0.0;
        double maximum = 1.0;

        bool operator==(const AxisRange &other) const
        {
            return minimum == other.minimum && maximum == other.maximum;
        }
    };

    enum class Type {
        Graph,
        CausesStrip
    };

    enum class SeriesStyle {
        Line,
        LinePoints,
        Points
    };

    struct Data {
        Type type = Type::Graph;
        SeriesStyle seriesStyle = SeriesStyle::Line;
        QString variableNameKey;
        QString title;
        double width = 480.0 * 5.0 / 7.0;
        double height = 360.0 * 5.0 / 7.0;
        std::optional<AxisRange> timeRange;
        std::optional<AxisRange> valueRange;

        bool operator==(const Data &other) const
        {
            return type == other.type && seriesStyle == other.seriesStyle && variableNameKey == other.variableNameKey
                && title == other.title && width == other.width && height == other.height && timeRange == other.timeRange
                && valueRange == other.valueRange;
        }
    };

    explicit ChartDefinition(EntityId id, Data data)
        : ViewElement(id, ElementKind::Chart)
        , m_data(std::move(data))
    {
    }

    const Data &data() const { return m_data; }

private:
    friend class Document;
    void setData(Data data) { m_data = std::move(data); }
    Data m_data;
};

class SliderGroupDefinition final : public ViewElement
{
public:
    struct Data {
        QVector<EntityId> parameterIds;
        double width = 320.0;
        double height = 160.0;

        bool operator==(const Data &other) const
        {
            return parameterIds == other.parameterIds && width == other.width && height == other.height;
        }
    };

    explicit SliderGroupDefinition(EntityId id, Data data)
        : ViewElement(id, ElementKind::SliderGroup)
        , m_data(std::move(data))
    {
    }

    const Data &data() const { return m_data; }

private:
    friend class Document;
    void setData(Data data) { m_data = std::move(data); }
    Data m_data;
};

class Document;

class ViewDefinition
{
public:
    explicit ViewDefinition(const Document &document, ViewId id, QString name, LayerId defaultLayerId)
        : m_document(document)
        , m_id(id)
        , m_name(std::move(name))
        , m_defaultLayerId(defaultLayerId)
        , m_layers {{defaultLayerId, QStringLiteral("Default"), true, true, false}}
    {
    }

    ViewId id() const { return m_id; }
    const QString &name() const { return m_name; }
    LayerId defaultLayerId() const { return m_defaultLayerId; }
    const QVector<LayerData> &layers() const { return m_layers; }
    const LayerData *findLayer(LayerId id) const;
    int layerIndex(LayerId id) const;
    bool isProjected(EntityId id) const;
    const ViewProjection *projection(EntityId id) const;
    LayerId layerId(EntityId id) const;
    Vec2 position(EntityId id) const;
    Route route(EntityId id) const;
    FontStyle fontStyle(EntityId id) const;
    int layerElementCount(LayerId id) const;
    QVector<const DocumentElement *> projectedElements() const;
    QVector<const ViewElement *> elements() const;

private:
    friend class Document;
    const Document &m_document;
    ViewId m_id = 0;
    QString m_name;
    LayerId m_defaultLayerId = 0;
    QVector<LayerData> m_layers;
    std::unordered_map<EntityId, ViewProjection> m_projections;
};

} // namespace qds::core
