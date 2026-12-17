#include "DiagramItems.h"
#include "DiagramPalette.h"
#include "LookupChoicePresentation.h"
#include "../../tests/profile/InteractiveCanvasProfile.h"

#include <QFontMetrics>
#include <QGraphicsScene>
#include <QIcon>
#include <QGraphicsSceneMouseEvent>
#include <QPainter>
#include <QPainterPath>
#include <QSignalBlocker>
#include <QStyleOptionGraphicsItem>
#include <QTransform>
#include <QtMath>
#include <core/formula/Formula.h>

#include <algorithm>
#include <cmath>
#include <limits>

namespace {

constexpr qreal arrowHalfAngle = 3.14159265358979323846 / 6.0;
constexpr qreal flowPipelineOffset = 3.0;
constexpr qreal flowSourcePipelineClearance = 2.0;

bool samePoint(const QPointF &left, const QPointF &right)
{
    return QLineF(left, right).length() < 1e-9;
}

QString viewObjectText(const qds::core::ViewElement &object)
{
    if (const auto *comment = dynamic_cast<const qds::core::Comment *>(&object))
        return (comment->content());
    if (const auto *loop = dynamic_cast<const qds::core::LoopIdentifier *>(&object))
        return loop->name();
    return {};
}

QString loopLabel(const qds::core::LoopIdentifier &loop)
{
    const QChar letter = loop.loopKind() == qds::core::LoopKind::Reinforcing ? QChar('R')
        : loop.loopKind() == qds::core::LoopKind::Balancing ? QChar('B') : QChar('L');
    return letter + QString::number(loop.serial());
}

QRectF loopNameRect()
{
    return QRectF(-60.0, 30.0, 120.0, 30.0);
}

QPainterPath cloudOutline()
{
    QPainterPath path;
    path.moveTo(-35.0, 12.0);
    path.cubicTo(-48.0, 12.0, -50.0, -4.0, -39.0, -10.0);
    path.cubicTo(-40.0, -24.0, -20.0, -28.0, -10.0, -17.0);
    path.cubicTo(0.0, -30.0, 20.0, -26.0, 25.0, -14.0);
    path.cubicTo(41.0, -20.0, 52.0, -5.0, 43.0, 6.0);
    path.cubicTo(48.0, 20.0, 25.0, 27.0, 12.0, 19.0);
    path.cubicTo(-5.0, 28.0, -30.0, 25.0, -35.0, 12.0);
    path.closeSubpath();
    QTransform scale;
    scale.scale(0.4, 0.4);
    return scale.map(path);
}

QRectF cloudNameRect()
{
    return QRectF(-60.0, 28.0, 120.0, 24.0);
}

QPointF boundaryPointOnPath(const QPainterPath &path, const QPointF &origin, const QPointF &target)
{
    const QPointF delta = target - origin;
    if (delta.isNull())
        return origin;
    const QLineF ray(origin, origin + delta * 1e6);
    QPointF farthest;
    double farthestDistance = -1.0;
    const QList<QPolygonF> polygons = path.toSubpathPolygons();
    for (const QPolygonF &polygon : polygons) {
        for (int index = 1; index < polygon.size(); ++index) {
            QPointF intersection;
            const QLineF edge(polygon[index - 1], polygon[index]);
            if (edge.intersects(ray, &intersection) != QLineF::BoundedIntersection)
                continue;
            const QPointF offset = intersection - origin;
            const double distance = offset.x() * offset.x() + offset.y() * offset.y();
            if (distance > farthestDistance) {
                farthest = intersection;
                farthestDistance = distance;
            }
        }
    }
    return farthestDistance < 0.0 ? origin : farthest;
}

QPolygonF offsetPolygon(const QPolygonF &points, double offset)
{
    QPolygonF result;
    if (points.size() < 2)
        return result;
    result.reserve(points.size());
    for (int index = 0; index < points.size(); ++index) {
        const QPointF before = index == 0 ? points[0] : points[index - 1];
        const QPointF after = index == points.size() - 1 ? points[index] : points[index + 1];
        const QLineF tangent(before, after);
        if (tangent.length() < 1e-9)
            return {};
        const QPointF normal(-tangent.dy() / tangent.length(), tangent.dx() / tangent.length());
        result.append(points[index] + normal * offset);
    }
    return result;
}

void splitBezier(const QVector<QPointF> &points, double t, QVector<QPointF> &left, QVector<QPointF> &right)
{
    QVector<QPointF> current = points;
    left.clear();
    right.clear();
    while (current.size() > 1) {
        left.append(current.front());
        right.prepend(current.back());
        QVector<QPointF> next;
        next.reserve(current.size() - 1);
        for (int index = 1; index < current.size(); ++index)
            next.append(current[index - 1] + (current[index] - current[index - 1]) * t);
        current = std::move(next);
    }
    left.append(current.front());
    right.prepend(current.front());
}

QPointF bezierPoint(const QVector<QPointF> &points, double t)
{
    const double u = 1.0 - t;
    return points[0] * (u * u) + points[1] * (2.0 * u * t) + points[2] * (t * t);
}

double bezierBoundary(const QVector<QPointF> &curve, const QPainterPath &shape, bool source)
{
    if (shape.isEmpty())
        return source ? 0.0 : 1.0;
    constexpr int sampleCount = 64;
    double inside = source ? 0.0 : 1.0;
    if (!shape.contains(bezierPoint(curve, inside)))
        return inside;
    for (int index = 1; index <= sampleCount; ++index) {
        const double t = source ? static_cast<double>(index) / sampleCount
                                : 1.0 - static_cast<double>(index) / sampleCount;
        if (shape.contains(bezierPoint(curve, t))) {
            inside = t;
            continue;
        }
        double low = source ? inside : t;
        double high = source ? t : inside;
        for (int iteration = 0; iteration < 20; ++iteration) {
            const double middle = (low + high) / 2.0;
            if (shape.contains(bezierPoint(curve, middle))) {
                if (source)
                    low = middle;
                else
                    high = middle;
            } else if (source) {
                high = middle;
            } else {
                low = middle;
            }
        }
        return (low + high) / 2.0;
    }
    return source ? 0.0 : 1.0;
}

QPainterPath bezierPath(const QVector<QPointF> &points)
{
    QPainterPath path;
    path.moveTo(points.front());
    path.quadTo(points[1], points[2]);
    return path;
}

QPainterPath clippedBezierPath(const QVector<QPointF> &points, DiagramItem *from, DiagramItem *to)
{
    if (points.size() < 3)
        return {};
    const QVector<QPointF> &curve = points;
    const double start = bezierBoundary(curve, from ? from->clipSceneShape() : QPainterPath(), true);
    const double end = bezierBoundary(curve, to ? to->clipSceneShape() : QPainterPath(), false);
    if (end <= start)
        return bezierPath(curve);
    QVector<QPointF> left;
    QVector<QPointF> visible;
    splitBezier(curve, start, left, visible);
    if (end < 1.0) {
        QVector<QPointF> right;
        splitBezier(visible, (end - start) / (1.0 - start), visible, right);
    }
    return bezierPath(visible);
}

QPolygonF trimTrailing(const QPolygonF &polygon, double length)
{
    QPolygonF trimmed;
    if (polygon.size() < 2)
        return trimmed;
    trimmed.append(polygon.front());
    double remaining = length;
    for (int index = 1; index < polygon.size(); ++index) {
        const QLineF segment(polygon[index - 1], polygon[index]);
        const double segmentLength = segment.length();
        if (segmentLength < 1e-9)
            continue;
        if (remaining >= segmentLength) {
            trimmed.append(polygon[index]);
            remaining -= segmentLength;
            if (remaining <= 1e-9)
                break;
            continue;
        }
        trimmed.append(segment.pointAt((segmentLength - remaining) / segmentLength));
        remaining = 0.0;
        break;
    }
    return trimmed.size() >= 2 && remaining <= 1e-9 ? trimmed : QPolygonF {};
}

QList<QPolygonF> trimmedPolygons(const QPainterPath &path, double trailingLength, double leadingLength = 0.0)
{
    QList<QPolygonF> result;
    const QList<QPolygonF> polygons = path.toSubpathPolygons();
    for (const QPolygonF &polygon : polygons) {
        QPolygonF trimmed = trimTrailing(polygon, trailingLength);
        if (trimmed.size() < 2)
            continue;
        if (leadingLength > 0.0) {
            std::reverse(trimmed.begin(), trimmed.end());
            trimmed = trimTrailing(trimmed, leadingLength);
            std::reverse(trimmed.begin(), trimmed.end());
        }
        if (trimmed.size() >= 2)
            result.append(trimmed);
    }
    return result;
}

} // namespace

QPointF DiagramItem::boundaryPointToward(const QPointF &target) const
{
    const QPointF delta = target - center();
    if (delta.isNull())
        return center();
    const QRectF bounds(-60.0, -25.0, 120.0, 50.0);
    const double xScale = std::abs(delta.x()) > 1e-12 ? bounds.width() / 2.0 / std::abs(delta.x()) : 1e12;
    const double yScale = std::abs(delta.y()) > 1e-12 ? bounds.height() / 2.0 / std::abs(delta.y()) : 1e12;
    return center() + delta * std::min(xScale, yScale);
}

QPainterPath DiagramItem::sceneShape() const
{
    return mapToScene(shape());
}

QPainterPath DiagramItem::clipSceneShape() const
{
    return sceneShape();
}

bool DiagramItem::containsScenePoint(const QPointF &position) const
{
    return sceneShape().contains(position);
}

void DiagramItem::setEndpointTargetHighlighted(bool highlighted)
{
    if (m_endpointTargetHighlighted == highlighted)
        return;
    m_endpointTargetHighlighted = highlighted;
    update();
}

void DiagramItem::setFontStyle(const qds::core::FontStyle &style)
{
    QFont font;
    if (!style.family.isEmpty())
        font.setFamily((style.family));
    if (style.pointSize > 0)
        font.setPointSize(style.pointSize);
    if (m_labelFont == font)
        return;
    prepareGeometryChange();
    m_labelFont = font;
    update();
}

QPen DiagramItem::outlinePen(const QColor &normalColor, qreal normalWidth, qreal selectedWidth, Qt::PenStyle normalStyle) const
{
    if (m_endpointTargetHighlighted) {
        QPen pen(diagram_palette::EndpointTargetColor, 3.0, Qt::DashLine);
        pen.setCosmetic(true);
        return pen;
    }
    return QPen(isSelected() ? diagram_palette::SelectionColor : normalColor,
        isSelected() ? selectedWidth : normalWidth, normalStyle);
}

void DiagramItem::updateDragCursor(Qt::KeyboardModifiers modifiers)
{
    if (flags() & ItemIsMovable)
        setCursor(modifiers & Qt::ControlModifier ? Qt::DragCopyCursor : Qt::ClosedHandCursor);
}

void DiagramItem::restoreHoverCursor()
{
    if (flags() & ItemIsMovable)
        setCursor(Qt::OpenHandCursor);
}

QVariant DiagramItem::itemChange(GraphicsItemChange change, const QVariant &value)
{
    if (change == ItemPositionHasChanged && scene() && (flags() & ItemIsMovable))
        emit positionChanged(id(), value.toPointF());
    return QGraphicsObject::itemChange(change, value);
}

void DiagramItem::mouseReleaseEvent(QGraphicsSceneMouseEvent *event)
{
    QGraphicsObject::mouseReleaseEvent(event);
    if (flags() & ItemIsMovable)
        emit moveFinished(id(), pos(), event->modifiers());
}

namespace {

std::optional<double> modelParameterValue(const qds::core::ModelElement &variable)
{
    if (!variable.isModelParameter() || !variable.dimensions().isEmpty())
        return std::nullopt;
    if (variable.kind() == qds::core::ElementKind::Stock)
        return qds::core::numericLiteralValue(static_cast<const qds::core::Stock &>(variable).initialFormula());
    return qds::core::numericLiteralValue(variable.formula());
}

QString literalValueText(const std::optional<double> &value)
{
    return value ? QString::number(*value, 'g', 15) : QString();
}

QString modelParameterChoiceText(const qds::core::ModelElement &variable)
{
    const auto *lookup = dynamic_cast<const qds::core::Lookup *>(&variable);
    if (!lookup || !lookup->isModelParameter())
        return {};
    const qds::core::LookupAlternative *choice = lookup->alternatives().defaultAlternative();
    return choice ? lookupChoiceDisplayText(lookup->alternatives(), *choice) : QString();
}

QString modelParameterToolTip(const qds::core::ModelElement &variable)
{
    const auto *lookup = dynamic_cast<const qds::core::Lookup *>(&variable);
    if (!lookup || !lookup->isModelParameter())
        return {};
    const qds::core::LookupAlternative *choice = lookup->alternatives().defaultAlternative();
    return choice ? lookup->displayName() + QStringLiteral("\n") + choice->displayName()
            + QStringLiteral("\n") + choice->choiceKey() : QString();
}

}

VariableItem::VariableItem(const qds::core::ModelElement &variable, const QPointF &position,
    const QString &previewName, QGraphicsItem *parent)
    : DiagramItem(parent)
    , m_id(variable.id())
    , m_name(previewName.isEmpty() ? variable.displayName() : previewName)
    , m_kind(variable.kind())
    , m_parameterValue(modelParameterValue(variable))
    , m_parameterChoiceText(modelParameterChoiceText(variable))
{
    setToolTip(modelParameterToolTip(variable));
    setFlags(ItemIsMovable | ItemIsSelectable | ItemSendsGeometryChanges);
    setCursor(Qt::OpenHandCursor);
    setPos(position);
}

int VariableItem::type() const
{
    return Type;
}

namespace {

void paintHeldMarker(QPainter *painter, const QRectF &rect)
{
    static const QIcon icon(QStringLiteral(":/icons/hold.svg"));
    icon.paint(painter, rect.toRect());
}

QSizeF variableBodySize(qds::core::ElementKind kind, const QString &name,
    const QString &parameterText, const QFont &font)
{
    if (kind == qds::core::ElementKind::Stock) {
        QSizeF size(120.0, 50.0);
        if (!parameterText.isEmpty())
            size.setHeight(size.height() + QFontMetricsF(font).height() + 2.0);
        return size;
    }
    const QFontMetricsF metrics(font);
    QSizeF size(std::ceil(metrics.horizontalAdvance(name)) + 8.0, metrics.height() + 8.0);
    if (!parameterText.isEmpty()) {
        size.setWidth(qMax(size.width(), std::ceil(metrics.horizontalAdvance(parameterText)) + 8.0));
        size.setHeight(size.height() + metrics.height() + 2.0);
    }
    return size;
}

} // namespace

QRectF VariableItem::bodyRect() const
{
    const QSizeF size = variableBodySize(m_kind, m_name, parameterDisplayText(), labelFont());
    return QRectF(-size.width() / 2.0, -size.height() / 2.0, size.width(), size.height());
}

QRectF VariableItem::boundingRect() const
{
    const bool externalValue = m_simulationActive && m_simulationValue && !isModelParameter();
    const qreal bottom = externalValue ? QFontMetricsF(labelFont()).height() + 7.0 : 15.0;
    return bodyRect().adjusted(-5.0, -7.0, 5.0, bottom);
}

QPainterPath VariableItem::shape() const
{
    QPainterPath path;
    path.addRect(bodyRect());
    if (m_simulationActive && m_simulationValue && !isModelParameter())
        path.addRect(valueRect());
    return path;
}

QRectF VariableItem::labelRect() const
{
    QRectF rect = bodyRect().adjusted(m_kind == qds::core::ElementKind::Stock ? 5.0 : 4.0, 0.0,
        m_kind == qds::core::ElementKind::Stock ? -5.0 : -4.0, 0.0);
    if (isModelParameter())
        rect.setHeight(QFontMetricsF(labelFont()).height() + 8.0);
    return rect;
}

QRectF VariableItem::valueRect() const
{
    if (!currentDisplayText())
        return {};
    if (!isModelParameter()) {
        const QRectF body = bodyRect();
        return QRectF(body.left(), body.bottom(), body.width(), QFontMetricsF(labelFont()).height() + 2.0);
    }
    QRectF rect = bodyRect().adjusted(4.0, 0.0, -4.0, 0.0);
    rect.setTop(labelRect().bottom());
    return rect;
}

void VariableItem::paint(QPainter *painter, const QStyleOptionGraphicsItem *, QWidget *)
{
    if (m_simulationActive)
        ++qds_interactive_canvas_profile::paints;
    painter->setRenderHint(QPainter::Antialiasing);
    painter->setFont(labelFont());
    const QColor emphasis = diagram_palette::EntityOutlineColor;
    painter->setPen(outlinePen(emphasis, 1.4, 2.0));
    painter->setBrush(diagram_palette::EntityFillColor);

    const QRectF textRect = labelRect();
    if (m_kind == qds::core::ElementKind::Stock)
        painter->drawRect(bodyRect());
    else {
        QPen border = isSelected() || isEndpointTargetHighlighted()
            ? outlinePen(emphasis, 1.4, 2.0) : QPen(Qt::NoPen);
        if (isSelected()) {
            border.setStyle(Qt::DashLine);
            border.setWidthF(2.0);
            border.setCosmetic(true);
        }
        painter->setPen(border);
        painter->drawRect(bodyRect());
    }

    painter->setPen(m_simulationActive ? diagram_palette::EntityTextColor
        : isModelParameter() ? diagram_palette::ModelParameterColor : diagram_palette::EntityTextColor);
    const QString label = painter->fontMetrics().elidedText(m_name, Qt::ElideRight, static_cast<int>(textRect.width()));
    painter->drawText(textRect, Qt::AlignCenter, label);
    if (currentDisplayText()) {
        if (isSelected() && !isModelParameter())
            painter->setPen(diagram_palette::SelectionColor);
        const QRectF value = valueRect();
        const QString text = painter->fontMetrics().elidedText(*currentDisplayText(),
            Qt::ElideRight, static_cast<int>(value.width()));
        painter->drawText(value, Qt::AlignCenter, text);
    }
    if (m_valueHeld)
        paintHeldMarker(painter, heldMarkerRect());
}

void VariableItem::setValueHeld(bool held)
{
    if (m_valueHeld == held)
        return;
    m_valueHeld = held;
    update();
}

QRectF VariableItem::heldMarkerRect() const
{
    return QRectF(bodyRect().right() - 16.0, bodyRect().top() + 2.0, 14.0, 14.0);
}

QString VariableItem::parameterDisplayText() const
{
    return m_parameterChoiceText.isEmpty() ? literalValueText(m_parameterValue) : m_parameterChoiceText;
}

std::optional<double> VariableItem::currentDisplayValue() const
{
    return m_simulationActive ? m_simulationValue : m_parameterValue;
}

std::optional<QString> VariableItem::currentDisplayText() const
{
    if (m_simulationActive && m_simulationValue)
        return literalValueText(m_simulationValue);
    if (isModelParameter())
        return parameterDisplayText();
    return std::nullopt;
}

bool VariableItem::setSimulationValue(std::optional<double> value, bool active)
{
    ++qds_interactive_canvas_profile::valueUpdates;
    const bool geometryChanged = (m_simulationActive && m_simulationValue && !isModelParameter())
        != (active && value && !isModelParameter());
    if (geometryChanged) {
        ++qds_interactive_canvas_profile::geometryChanges;
        prepareGeometryChange();
    }
    m_simulationValue = value;
    m_simulationActive = active;
    update();
    return geometryChanged;
}

QPointF VariableItem::boundaryPointToward(const QPointF &target) const
{
    const QPointF delta = target - pos();
    if (delta.isNull())
        return pos();

    const QRectF body = bodyRect();
    const double xScale = std::abs(delta.x()) > 1e-12 ? body.width() / 2.0 / std::abs(delta.x()) : 1e12;
    const double yScale = std::abs(delta.y()) > 1e-12 ? body.height() / 2.0 / std::abs(delta.y()) : 1e12;
    return center() + delta * std::min(xScale, yScale);
}

void VariableItem::refresh(const qds::core::ModelElement &variable, const QPointF &position)
{
    const std::optional<double> literalValue = modelParameterValue(variable);
    const QString choiceText = modelParameterChoiceText(variable);
    const QString parameterText = choiceText.isEmpty() ? literalValueText(literalValue) : choiceText;
    const QSizeF nextSize = variableBodySize(variable.kind(), variable.displayName(), parameterText, labelFont());
    if (nextSize != bodyRect().size())
        prepareGeometryChange();
    m_name = (variable.displayName());
    m_kind = variable.kind();
    m_parameterValue = literalValue;
    m_parameterChoiceText = choiceText;
    setToolTip(modelParameterToolTip(variable));
    if (pos() != position)
        setPos(position);
    update();
}

ViewObjectItem::ViewObjectItem(const qds::core::ViewElement &object, const QPointF &position, QGraphicsItem *parent)
    : DiagramItem(parent)
    , m_id(object.id())
    , m_text(viewObjectText(object))
    , m_kind(object.kind())
{
    if (const auto *loop = dynamic_cast<const qds::core::LoopIdentifier *>(&object)) {
        m_loopLabel = ::loopLabel(*loop);
        m_loopKind = loop->loopKind();
        m_loopDirection = loop->direction();
    }
    setFlags(ItemIsMovable | ItemIsSelectable | ItemSendsGeometryChanges);
    setCursor(Qt::OpenHandCursor);
    setPos(position);
}

int ViewObjectItem::type() const
{
    return Type;
}

QRectF ViewObjectItem::boundingRect() const
{
    if (m_kind == qds::core::ElementKind::Cloud)
        return cloudOutline().boundingRect().adjusted(-2.0, -2.0, 2.0, 2.0);
    if (m_kind == qds::core::ElementKind::LoopIdentifier)
        return QRectF(-65.0, -35.0, 130.0, 100.0);
    return QRectF(-65.0, -32.0, 130.0, 72.0);
}

QPainterPath ViewObjectItem::shape() const
{
    if (m_kind == qds::core::ElementKind::Cloud)
        return cloudOutline();
    QPainterPath path;
    if (m_kind == qds::core::ElementKind::LoopIdentifier) {
        path.addRect(QRectF(-30.0, -30.0, 60.0, 60.0));
        path.addRect(loopNameRect());
    } else {
        path.addRect(QRectF(-60.0, -25.0, 120.0, 50.0));
    }
    return path;
}

QRectF ViewObjectItem::labelRect() const
{
    return m_kind == qds::core::ElementKind::LoopIdentifier ? loopNameRect() : QRectF(-60.0, -25.0, 120.0, 50.0);
}

void ViewObjectItem::paint(QPainter *painter, const QStyleOptionGraphicsItem *, QWidget *)
{
    painter->setRenderHint(QPainter::Antialiasing);
    painter->setFont(labelFont());
    painter->setPen(outlinePen(diagram_palette::EntityOutlineColor, 1.4, 2.0));
    painter->setBrush(diagram_palette::EntityFillColor);
    QRectF textRect(-60.0, -25.0, 120.0, 50.0);
    if (m_kind == qds::core::ElementKind::Cloud) {
        painter->drawPath(cloudOutline());
        textRect = cloudNameRect();
    } else if (m_kind == qds::core::ElementKind::LoopIdentifier) {
        painter->setBrush(Qt::NoBrush);
        painter->setPen(outlinePen(diagram_palette::EntityOutlineColor, 2.2, 2.8));
        QPainterPath arc;
        arc.moveTo(24.0 * qCos(qDegreesToRadians(30.0)), -24.0 * qSin(qDegreesToRadians(30.0)));
        arc.arcTo(QRectF(-24.0, -24.0, 48.0, 48.0), 30.0,
            m_loopDirection == qds::core::LoopDirection::Clockwise ? -300.0 : 300.0);
        painter->drawPath(arc);
        const QPointF tip = arc.currentPosition();
        const QLineF tangent(arc.pointAtPercent(0.97), tip);
        const QPointF unit = tangent.length() > 0.0 ? (tip - tangent.p1()) / tangent.length() : QPointF(1.0, 0.0);
        const QPointF normal(-unit.y(), unit.x());
        QPolygonF head;
        head << tip << tip - unit * 10.0 + normal * 4.0 << tip - unit * 10.0 - normal * 4.0;
        painter->setBrush(diagram_palette::EntityOutlineColor);
        painter->drawPolygon(head);
        painter->drawText(QRectF(-24.0, -20.0, 48.0, 40.0), Qt::AlignCenter, m_loopLabel);
        textRect = loopNameRect();
    } else {
        painter->setBrush(diagram_palette::CommentFillColor);
        painter->drawRect(textRect);
    }
    painter->setPen(diagram_palette::EntityTextColor);
    painter->drawText(textRect, Qt::AlignCenter,
                      painter->fontMetrics().elidedText(m_text, Qt::ElideRight, static_cast<int>(textRect.width())));
}

QPointF ViewObjectItem::boundaryPointToward(const QPointF &target) const
{
    if (m_kind != qds::core::ElementKind::Cloud)
        return DiagramItem::boundaryPointToward(target);
    QPainterPath boundary = cloudOutline();
    boundary.addRect(cloudNameRect());
    return boundaryPointOnPath(mapToScene(boundary), center(), target);
}

QPainterPath ViewObjectItem::clipSceneShape() const
{
    if (m_kind != qds::core::ElementKind::Cloud)
        return DiagramItem::clipSceneShape();
    QPainterPath namePath;
    namePath.addRect(cloudNameRect());
    return mapToScene(cloudOutline().united(namePath));
}

void ViewObjectItem::refresh(const qds::core::ViewElement &object, const QPointF &position)
{
    m_text = viewObjectText(object);
    if (const auto *loop = dynamic_cast<const qds::core::LoopIdentifier *>(&object)) {
        m_loopLabel = ::loopLabel(*loop);
        m_loopKind = loop->loopKind();
        m_loopDirection = loop->direction();
    }
    if (pos() != position)
        setPos(position);
    update();
}

RoutedItem::RoutedItem(DiagramItem *from, DiagramItem *to, const qds::core::Route &route, QGraphicsItem *parent)
    : DiagramItem(parent)
    , m_from(from)
    , m_to(to)
    , m_route(route)
{
    setFlag(ItemIsSelectable);
    setZValue(1.0);
}

QRectF RoutedItem::boundingRect() const
{
    const QPainterPath path = geometryPath();
    const QRectF bounds = path.boundingRect().united(path.controlPointRect());
    return bounds.adjusted(-16.0, -16.0, 16.0, 16.0);
}

QPainterPath RoutedItem::shape() const
{
    QPainterPathStroker stroker;
    stroker.setWidth(12.0);
    return stroker.createStroke(geometryPath());
}

void RoutedItem::previewEndpoint(int index, const QPointF &position)
{
    if (index != -1 && index != -2)
        return;
    prepareGeometryChange();
    m_previewEndpoint = index;
    m_previewPosition = position;
    m_geometryCacheValid = false;
    update();
}

void RoutedItem::clearEndpointPreview()
{
    if (m_previewEndpoint == 0)
        return;
    prepareGeometryChange();
    m_previewEndpoint = 0;
    m_previewPosition = {};
    m_geometryCacheValid = false;
    update();
}

void RoutedItem::paint(QPainter *painter, const QStyleOptionGraphicsItem *, QWidget *)
{
    painter->setRenderHint(QPainter::Antialiasing);
    const QPen pen = outlinePen(diagram_palette::EntityOutlineColor, 2.4, 3.4);
    painter->setPen(pen);
    painter->setBrush(pen.color());
    for (const QPainterPath &path : linePaths())
        painter->drawPath(path);
    const QPolygonF arrow = arrowHead();
    if (!arrow.isEmpty())
        painter->drawPolygon(arrow);
    const QPainterPath sourceArrow = sourceArrowPath();
    if (!sourceArrow.isEmpty()) {
        painter->setBrush(Qt::NoBrush);
        painter->drawPath(sourceArrow);
    }
}

bool RoutedItem::connects(qds::core::EntityId id) const
{
    return (m_from && m_from->id() == id) || (m_to && m_to->id() == id);
}

QPainterPath RoutedItem::sceneShape() const
{
    QPainterPath path;
    path.addRect(QRectF(center() - QPointF(60.0, 25.0), QSizeF(120.0, 50.0)));
    return path;
}

QVector<QPainterPath> RoutedItem::linePaths() const
{
    return {geometryPath()};
}

QPainterPath RoutedItem::geometryPath() const
{
    if (m_geometryCacheValid)
        return m_geometryCache;
    m_geometryCacheValid = true;
    if (m_route.mode == qds::core::RouteMode::Bezier) {
        const QVector<QPointF> curve = points(false);
        if (curve.size() >= 3) {
            m_geometryCache = clippedBezierPath(curve,
                m_previewEndpoint == -1 ? nullptr : m_from,
                m_previewEndpoint == -2 ? nullptr : m_to);
            return m_geometryCache;
        }
    }
    const QVector<QPointF> pathPoints = points(true);
    QPainterPath path;
    if (pathPoints.size() < 2)
        return path;
    path.moveTo(pathPoints.front());
    for (int index = 1; index < pathPoints.size(); ++index)
        path.lineTo(pathPoints[index]);
    m_geometryCache = path;
    return m_geometryCache;
}

qreal RoutedItem::arrowSize() const
{
    return 10.0;
}

namespace {

QPolygonF arrowPolygon(const QPointF &tip, const QLineF &interior, qreal size)
{
    if (interior.length() < 1e-9)
        return {};
    const qreal angle = std::atan2(-interior.dy(), interior.dx());
    const QPointF arrow1 = tip + QPointF(std::cos(angle + arrowHalfAngle) * size,
        -std::sin(angle + arrowHalfAngle) * size);
    const QPointF arrow2 = tip + QPointF(std::cos(angle - arrowHalfAngle) * size,
        -std::sin(angle - arrowHalfAngle) * size);
    return QPolygonF({tip, arrow1, arrow2});
}

} // namespace

QPolygonF RoutedItem::arrowHead() const
{
    const QPainterPath path = geometryPath();
    if (path.elementCount() < 2)
        return {};
    const QPointF end = path.elementAt(path.elementCount() - 1);
    const QPointF before = path.elementAt(path.elementCount() - 2);
    return arrowPolygon(end, QLineF(end, before), arrowSize());
}

QPainterPath RoutedItem::sourceArrowPath() const
{
    return {};
}

void RoutedItem::updateLayout(const qds::core::Route &route)
{
    prepareGeometryChange();
    m_route = route;
    m_geometryCacheValid = false;
    update();
}

void RoutedItem::updateLayout(DiagramItem *from, DiagramItem *to)
{
    prepareGeometryChange();
    m_from = from;
    m_to = to;
    m_geometryCacheValid = false;
    update();
}

void RoutedItem::updateLayout()
{
    prepareGeometryChange();
    m_geometryCacheValid = false;
    update();
}

void RoutedItem::setAutomaticRoute(const qds::core::Route &route)
{
    qds::core::Route automatic = route;
    for (qds::core::RoutePoint &point : automatic.controlPoints) {
        const QPointF absolute(point.relative.x, point.relative.y);
        point = routePointFromScene(absolute);
        point.automatic = true;
    }
    updateLayout(automatic);
}

void RoutedItem::setRoute(const qds::core::Route &route)
{
    updateLayout(route);
}

void RoutedItem::rebind(DiagramItem *from, DiagramItem *to)
{
    updateLayout(from, to);
}

void RoutedItem::updatePosition()
{
    updateLayout();
}

void RoutedItem::routeFrame(QPointF &from, QPointF &delta, QPointF &normal) const
{
    const QPointF fromPosition = m_from ? m_from->center() : m_fallbackPosition + QPointF(-60.0, 0.0);
    const QPointF toPosition = m_to ? m_to->center() : m_fallbackPosition + QPointF(60.0, 0.0);
    from = fromPosition;
    delta = toPosition - fromPosition;
    const double length = std::sqrt(delta.x() * delta.x() + delta.y() * delta.y());
    normal = length > 1e-9 ? QPointF(-delta.y() / length, delta.x() / length) : QPointF();
}

QPointF RoutedItem::scenePoint(const qds::core::RoutePoint &point) const
{
    QPointF from;
    QPointF delta;
    QPointF normal;
    routeFrame(from, delta, normal);
    return from + delta * point.relative.x + normal * point.relative.y;
}

QPointF RoutedItem::curveHandlePosition(const qds::core::RoutePoint &point) const
{
    QPointF from;
    QPointF delta;
    QPointF normal;
    routeFrame(from, delta, normal);
    const QPointF control = from + delta * point.relative.x + normal * point.relative.y;
    return (from + 2.0 * control + from + delta) / 4.0;
}

qds::core::RoutePoint RoutedItem::curveHandleToRoutePoint(const QPointF &position) const
{
    QPointF from;
    QPointF delta;
    QPointF normal;
    routeFrame(from, delta, normal);
    return routePointFromScene(2.0 * position - from - delta / 2.0);
}

qds::core::RoutePoint RoutedItem::routePointFromScene(const QPointF &position) const
{
    QPointF from;
    QPointF delta;
    QPointF normal;
    routeFrame(from, delta, normal);
    const QPointF offset = position - from;
    const double lengthSquared = delta.x() * delta.x() + delta.y() * delta.y();
    if (lengthSquared < 1e-12)
        return {};
    return {{QPointF::dotProduct(offset, delta) / lengthSquared, QPointF::dotProduct(offset, normal)}, false};
}

QVector<QPointF> RoutedItem::points(bool visible) const
{
    QVector<QPointF> controls;
    for (const qds::core::RoutePoint &point : m_previewEndpoint == 0 ? m_route.controlPoints : QVector<qds::core::RoutePoint> {}) {
        const QPointF candidate = scenePoint(point);
        if ((m_from && samePoint(candidate, m_from->center())) || (m_to && samePoint(candidate, m_to->center())))
            continue;
        if (controls.isEmpty() || !samePoint(candidate, controls.back()))
            controls.append(candidate);
    }

    const QPointF fromTarget = !controls.isEmpty() ? controls.front()
        : m_to ? m_to->center() : m_fallbackPosition;
    const QPointF toTarget = !controls.isEmpty() ? controls.back()
        : m_from ? m_from->center() : m_fallbackPosition;
    QPointF start = m_fallbackPosition + QPointF(-60.0, 0.0);
    if (m_previewEndpoint == -1)
        start = m_previewPosition;
    else if (m_from)
        start = visible ? m_from->boundaryPointToward(fromTarget) : m_from->center();
    QPointF end = m_fallbackPosition + QPointF(60.0, 0.0);
    if (m_previewEndpoint == -2)
        end = m_previewPosition;
    else if (m_to)
        end = visible ? m_to->boundaryPointToward(toTarget) : m_to->center();
    QVector<QPointF> result;
    if (m_route.mode == qds::core::RouteMode::Straight || m_route.mode == qds::core::RouteMode::Bezier
        || !controls.isEmpty()) {
        result = {start};
        result += controls;
        result.append(end);
    } else {
        const double middleX = (start.x() + end.x()) / 2.0;
        result = {start, QPointF(middleX, start.y()), QPointF(middleX, end.y()), end};
    }

    QVector<QPointF> normalized;
    for (const QPointF &point : result) {
        if (normalized.isEmpty() || !samePoint(point, normalized.back()))
            normalized.append(point);
    }
    return normalized;
}

ArrowItem::ArrowItem(qds::core::EntityId id, DiagramItem *from, DiagramItem *to, const qds::core::Route &route, QGraphicsItem *parent)
    : RoutedItem(from, to, route, parent)
    , m_id(id)
{
}

int ArrowItem::type() const
{
    return Type;
}

Qt::PenStyle ArrowItem::lineStyle() const
{
    return Qt::SolidLine;
}

QPointF ArrowItem::polarityPosition() const
{
    const QPainterPath path = geometryPath();
    if (path.elementCount() < 2)
        return {};
    const QPointF end = path.currentPosition();
    const QLineF tangent(path.pointAtPercent(0.95), end);
    if (tangent.length() < 1e-9)
        return end;
    const QPointF unit = (tangent.p2() - tangent.p1()) / tangent.length();
    const QPointF normal(-unit.y(), unit.x());
    return end - unit * 12.0 + normal * 14.0;
}

QVector<QLineF> ArrowItem::delayMarks() const
{
    const QPainterPath path = geometryPath();
    if (path.elementCount() < 2)
        return {};
    const QPointF center = path.pointAtPercent(0.5);
    const QLineF tangent(path.pointAtPercent(0.48), path.pointAtPercent(0.52));
    if (tangent.length() < 1e-9)
        return {};
    const QPointF unit = (tangent.p2() - tangent.p1()) / tangent.length();
    const QPointF normal(-unit.y(), unit.x());
    return {
        QLineF(center - unit * 2.5 - normal * 5.0, center - unit * 2.5 + normal * 5.0),
        QLineF(center + unit * 2.5 - normal * 5.0, center + unit * 2.5 + normal * 5.0)};
}

void ArrowItem::refresh(const qds::core::Connector &connector)
{
    m_polarity = connector.polarity();
    m_delayMark = connector.hasDelayMark();
    update();
}

void ArrowItem::paint(QPainter *painter, const QStyleOptionGraphicsItem *option, QWidget *widget)
{
    Q_UNUSED(option)
    Q_UNUSED(widget)
    painter->setRenderHint(QPainter::Antialiasing);
    const QPen pen = outlinePen(diagram_palette::ArrowOutlineColor, 1.4, 2.4, lineStyle());
    painter->setPen(pen);
    painter->drawPath(geometryPath());
    painter->setBrush(pen.color());
    const QPolygonF arrow = arrowHead();
    if (!arrow.isEmpty())
        painter->drawPolygon(arrow);
    if (m_polarity != qds::core::ConnectorPolarity::None) {
        const QPointF position = polarityPosition();
        const QString text = m_polarity == qds::core::ConnectorPolarity::Positive
            ? QStringLiteral("+") : QString(QChar(0x2212));
        painter->drawText(QRectF(position - QPointF(10.0, 10.0), QSizeF(20.0, 20.0)), Qt::AlignCenter, text);
    }
    if (m_delayMark) {
        for (const QLineF &mark : delayMarks())
            painter->drawLine(mark);
    }
}

FlowItem::FlowItem(
    const qds::core::Flow &flow,
    DiagramItem *from,
    DiagramItem *to,
    const qds::core::Route &route,
    const QPointF &fallbackPosition,
    QGraphicsItem *parent)
    : RoutedItem(from, to, route, parent)
    , m_id(flow.id())
    , m_name((flow.displayName()))
    , m_parameterValue(modelParameterValue(flow))
    , m_bidirectional(flow.boundaryCheck() && flow.boundaryCheck()->minimum < 0.0)
{
    m_fallbackPosition = fallbackPosition;
}

int FlowItem::type() const
{
    return Type;
}

QPainterPath FlowItem::sourceArrowPath() const
{
    if (!m_bidirectional)
        return {};
    const QPainterPath path = geometryPath();
    if (path.elementCount() < 2)
        return {};
    const QPointF start = path.elementAt(0);
    const QPointF after = path.elementAt(1);
    const QPolygonF arrow = arrowPolygon(start, QLineF(start, after), arrowSize());
    if (arrow.isEmpty())
        return {};
    QPainterPath result;
    result.moveTo(arrow[1]);
    result.lineTo(arrow[0]);
    result.lineTo(arrow[2]);
    return result;
}

QVector<QPainterPath> FlowItem::linePaths() const
{
    const qreal leadingLength = m_bidirectional
        ? flowPipelineOffset / std::tan(arrowHalfAngle) + flowSourcePipelineClearance : 0.0;
    const QList<QPolygonF> polygons = trimmedPolygons(geometryPath(), arrowSize(), leadingLength);
    QVector<QPainterPath> result;
    if (polygons.isEmpty())
        return result;
    for (double offset : {-flowPipelineOffset, flowPipelineOffset}) {
        QPainterPath path;
        for (const QPolygonF &polygon : polygons) {
            const QPolygonF shifted = offsetPolygon(polygon, offset);
            if (shifted.size() < 2)
                continue;
            path.moveTo(shifted.front());
            for (int index = 1; index < shifted.size(); ++index)
                path.lineTo(shifted[index]);
        }
        result.append(path);
    }
    return result;
}

QPointF FlowItem::center() const
{
    return geometryPath().pointAtPercent(0.5);
}

QPointF FlowItem::boundaryPointToward(const QPointF &target) const
{
    return boundaryPointOnPath(clipSceneShape(), center(), target);
}

QPainterPath FlowItem::clipSceneShape() const
{
    const QRectF label = labelRect();
    if (label.isNull())
        return RoutedItem::sceneShape();
    QPainterPath labelPath;
    labelPath.addRect(label);
    return RoutedItem::sceneShape().united(labelPath);
}

QRectF FlowItem::boundingRect() const
{
    return RoutedItem::boundingRect().united(labelRect().adjusted(-2.0, -2.0, 2.0, 2.0))
        .united(valueRect().adjusted(-2.0, -2.0, 2.0, 2.0));
}

QPainterPath FlowItem::shape() const
{
    QPainterPath path = RoutedItem::shape();
    path.addRect(labelRect());
    path.addRect(valueRect());
    return path;
}

QRectF FlowItem::labelRect() const
{
    const QPainterPath path = geometryPath();
    if (path.isEmpty())
        return {};
    const QPointF center = path.pointAtPercent(0.5);
    return QRectF(center + QPointF(-60.0, 16.0), QSizeF(120.0, 24.0));
}

QRectF FlowItem::valueRect() const
{
    if (m_simulationActive) {
        if (!m_simulationValue)
            return {};
    } else if (!m_parameterValue) {
        return {};
    }
    QRectF rect = labelRect();
    rect.setTop(rect.bottom());
    rect.setHeight(QFontMetricsF(labelFont()).height() + 2.0);
    return rect;
}

bool FlowItem::setSimulationValue(std::optional<double> value, bool active)
{
    ++qds_interactive_canvas_profile::valueUpdates;
    const bool geometryChanged = (m_simulationActive && m_simulationValue.has_value()) != (active && value.has_value());
    if (geometryChanged) {
        ++qds_interactive_canvas_profile::geometryChanges;
        prepareGeometryChange();
    }
    m_simulationValue = value;
    m_simulationActive = active;
    update();
    return geometryChanged;
}

void FlowItem::setValueHeld(bool held)
{
    if (m_valueHeld == held)
        return;
    m_valueHeld = held;
    update();
}

QRectF FlowItem::heldMarkerRect() const
{
    const QRectF label = labelRect();
    return label.isEmpty() ? QRectF() : QRectF(label.right() - 16.0, label.top() + 2.0, 14.0, 14.0);
}

void FlowItem::paint(QPainter *painter, const QStyleOptionGraphicsItem *option, QWidget *widget)
{
    if (m_simulationActive)
        ++qds_interactive_canvas_profile::paints;
    painter->setFont(labelFont());
    RoutedItem::paint(painter, option, widget);
    painter->setBrush(diagram_palette::EntityFillColor);
    for (const QPolygonF &polygon : valvePolygons())
        painter->drawPolygon(polygon);
    const QPainterPath path = geometryPath();
    if (!path.isEmpty()) {
        painter->setPen(isSelected() ? diagram_palette::SelectionColor
            : !m_simulationActive && m_parameterValue
                ? diagram_palette::ModelParameterColor : diagram_palette::EntityTextColor);
        QRectF textRect = labelRect();
        textRect.setHeight(24.0);
        painter->drawText(textRect, Qt::AlignCenter, painter->fontMetrics().elidedText(m_name, Qt::ElideRight, 120));
        if (m_simulationActive && m_simulationValue)
            painter->drawText(valueRect(), Qt::AlignCenter, literalValueText(m_simulationValue));
        else if (!m_simulationActive && m_parameterValue)
            painter->drawText(valueRect(), Qt::AlignCenter, literalValueText(m_parameterValue));
        if (m_valueHeld)
            paintHeldMarker(painter, heldMarkerRect());
    }
}

QVector<QPolygonF> FlowItem::valvePolygons() const
{
    const QPainterPath path = geometryPath();
    if (path.length() < 1e-9)
        return {};
    const QPointF center = path.pointAtPercent(0.5);
    const QLineF tangent(path.pointAtPercent(0.4999), path.pointAtPercent(0.5001));
    if (tangent.length() < 1e-9)
        return {};
    const QPointF direction(tangent.dx() / tangent.length(), tangent.dy() / tangent.length());
    const QPointF normal(-direction.y(), direction.x());
    const QPointF positive = center + normal * 12.0;
    const QPointF negative = center - normal * 12.0;
    return {
        QPolygonF({positive - direction * 10.0, center, positive + direction * 10.0}),
        QPolygonF({negative - direction * 10.0, center, negative + direction * 10.0})};
}

void FlowItem::refresh(
    const qds::core::Flow &flow,
    DiagramItem *from,
    DiagramItem *to,
    const QPointF &fallbackPosition)
{
    prepareGeometryChange();
    m_name = (flow.displayName());
    m_parameterValue = modelParameterValue(flow);
    m_bidirectional = flow.boundaryCheck() && flow.boundaryCheck()->minimum < 0.0;
    m_from = from;
    m_to = to;
    m_fallbackPosition = fallbackPosition;
    update();
}

ControlPointHandle::ControlPointHandle(qds::core::EntityId id, int index, Role role, const QPointF &position)
    : m_routeId(id)
    , m_index(index)
    , m_role(role)
{
    setFlags(ItemIsMovable | ItemSendsGeometryChanges);
    setAcceptedMouseButtons(Qt::LeftButton);
    setFlag(ItemIgnoresTransformations);
    setZValue(10.0);
    setPos(position);
}

int ControlPointHandle::type() const
{
    return Type;
}

QRectF ControlPointHandle::boundingRect() const
{
    return QRectF(-7.0, -7.0, 14.0, 14.0);
}

void ControlPointHandle::paint(QPainter *painter, const QStyleOptionGraphicsItem *, QWidget *)
{
    painter->setRenderHint(QPainter::Antialiasing);
    const QColor color = m_role == Role::ControlPoint ? diagram_palette::SelectionColor
        : m_role == Role::Source ? diagram_palette::SourceHandleColor : diagram_palette::TargetHandleColor;
    painter->setPen(QPen(Qt::white, 1.5));
    painter->setBrush(color);
    painter->drawEllipse(QRectF(-5.0, -5.0, 10.0, 10.0));
}

void ControlPointHandle::assign(qds::core::EntityId id, int index, Role role, const QPointF &position)
{
    const QSignalBlocker blocker(this);
    m_routeId = id;
    m_index = index;
    m_role = role;
    setPos(position);
    setEnabled(true);
    show();
}

QVariant ControlPointHandle::itemChange(GraphicsItemChange change, const QVariant &value)
{
    if (change == ItemPositionHasChanged && scene())
        emit moved(m_routeId, m_index, value.toPointF());
    return QGraphicsObject::itemChange(change, value);
}

void ControlPointHandle::mouseReleaseEvent(QGraphicsSceneMouseEvent *event)
{
    QGraphicsObject::mouseReleaseEvent(event);
    emit finished(m_routeId, m_index, pos());
}

void ControlPointHandle::mouseDoubleClickEvent(QGraphicsSceneMouseEvent *event)
{
    if (m_index >= 0) {
        emit removeRequested(m_routeId, m_index);
        event->accept();
        return;
    }
    QGraphicsObject::mouseDoubleClickEvent(event);
}
