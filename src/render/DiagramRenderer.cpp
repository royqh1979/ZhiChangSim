#include "DiagramRenderer.h"

#include "DiagramPalette.h"

#include <QFontMetricsF>
#include <QImageWriter>
#include <QPainter>
#include <QPainterPath>
#include <QSaveFile>
#include <QtMath>

#include <algorithm>
#include <cmath>
#include <limits>

using namespace qds::core;

namespace qds::render {
namespace {

bool hasView(const Document &document, ViewId id)
{
    for (const ViewDefinition *view : document.views()) {
        if (view->id() == id)
            return true;
    }
    return false;
}

QPointF point(Vec2 value)
{
    return {value.x, value.y};
}

QFont itemFont(const ViewProjection &projection)
{
    QFont font;
    if (!projection.font.family.isEmpty())
        font.setFamily(projection.font.family);
    if (projection.font.pointSize > 0)
        font.setPointSize(projection.font.pointSize);
    return font;
}

QString parameterText(const Document &document, const ModelElement &element)
{
    if (!document.isModelParameter(element.id()))
        return {};
    if (const auto *lookup = dynamic_cast<const Lookup *>(&element)) {
        const LookupAlternative *choice = lookup->alternatives().defaultAlternative();
        return choice ? choice->displayName() : QString();
    }
    const std::optional<double> value = document.scalarLiteralTargetValue(element.id());
    return value ? QString::number(*value, 'g', 12) : QString();
}

QRectF variableRect(const Document &document, const ModelElement &element, const ViewProjection &projection)
{
    const QFont font = itemFont(projection);
    const QFontMetricsF metrics(font);
    const QString parameter = parameterText(document, element);
    QSizeF size;
    if (element.kind() == ElementKind::Stock) {
        size = QSizeF(120.0, 50.0);
        if (!parameter.isEmpty())
            size.setHeight(size.height() + metrics.height() + 2.0);
    } else {
        size = QSizeF(std::ceil(metrics.horizontalAdvance(element.displayName())) + 8.0, metrics.height() + 8.0);
        if (!parameter.isEmpty()) {
            size.setWidth(qMax(size.width(), std::ceil(metrics.horizontalAdvance(parameter)) + 8.0));
            size.setHeight(size.height() + metrics.height() + 2.0);
        }
    }
    const QPointF center = point(projection.position);
    return QRectF(center - QPointF(size.width() / 2.0, size.height() / 2.0), size);
}

QRectF elementRect(const Document &document, const DocumentElement &element, const ViewProjection &projection)
{
    const QPointF center = point(projection.position);
    if (const auto *model = dynamic_cast<const ModelElement *>(&element)) {
        if (element.kind() != ElementKind::Flow)
            return variableRect(document, *model, projection);
    }
    if (element.kind() == ElementKind::Cloud)
        return QRectF(center + QPointF(-60.0, -15.0), QSizeF(120.0, 70.0));
    if (element.kind() == ElementKind::LoopIdentifier)
        return QRectF(center + QPointF(-65.0, -35.0), QSizeF(130.0, 100.0));
    if (element.kind() == ElementKind::Comment)
        return QRectF(center + QPointF(-65.0, -32.0), QSizeF(130.0, 72.0));
    if (const auto *chart = dynamic_cast<const ChartDefinition *>(&element)) {
        return QRectF(center - QPointF(chart->data().width / 2.0, chart->data().height / 2.0),
            QSizeF(chart->data().width, chart->data().height));
    }
    if (const auto *panel = dynamic_cast<const SliderGroupDefinition *>(&element)) {
        return QRectF(center - QPointF(panel->data().width / 2.0, panel->data().height / 2.0),
            QSizeF(panel->data().width, panel->data().height));
    }
    return QRectF(center + QPointF(-60.0, -25.0), QSizeF(120.0, 50.0));
}

QPointF boundaryPoint(const QRectF &rect, const QPointF &target)
{
    const QPointF center = rect.center();
    const QPointF delta = target - center;
    if (delta.isNull())
        return center;
    const double tx = std::abs(delta.x()) < 1e-9 ? std::numeric_limits<double>::infinity()
        : (rect.width() / 2.0) / std::abs(delta.x());
    const double ty = std::abs(delta.y()) < 1e-9 ? std::numeric_limits<double>::infinity()
        : (rect.height() / 2.0) / std::abs(delta.y());
    return center + delta * std::min(tx, ty);
}

QPointF routePoint(const RoutePoint &point, const QPointF &from, const QPointF &to)
{
    const QPointF delta = to - from;
    const double length = std::sqrt(delta.x() * delta.x() + delta.y() * delta.y());
    const QPointF normal = length > 1e-9 ? QPointF(-delta.y() / length, delta.x() / length) : QPointF();
    return from + delta * point.relative.x + normal * point.relative.y;
}

QPainterPath routePath(const Route &route, const QRectF &fromRect, const QRectF &toRect)
{
    const QPointF from = fromRect.center();
    const QPointF to = toRect.center();
    QVector<QPointF> controls;
    for (const RoutePoint &point : route.controlPoints)
        controls.push_back(routePoint(point, from, to));
    const QPointF start = boundaryPoint(fromRect, controls.isEmpty() ? to : controls.front());
    const QPointF end = boundaryPoint(toRect, controls.isEmpty() ? from : controls.back());
    QPainterPath path(start);
    if (route.mode == RouteMode::Bezier && controls.size() == 1)
        path.quadTo(controls.front(), end);
    else if (route.mode == RouteMode::Bezier && controls.size() >= 2)
        path.cubicTo(controls[0], controls[1], end);
    else {
        if (route.mode == RouteMode::Orthogonal && controls.isEmpty()) {
            const double middle = (start.x() + end.x()) / 2.0;
            path.lineTo(middle, start.y());
            path.lineTo(middle, end.y());
        } else {
            for (const QPointF &control : controls)
                path.lineTo(control);
        }
        path.lineTo(end);
    }
    return path;
}

QPolygonF arrowHead(const QPointF &tip, const QPointF &before, double size = 10.0)
{
    const QLineF line(tip, before);
    if (line.length() < 1e-9)
        return {};
    const double angle = std::atan2(-line.dy(), line.dx());
    const double spread = 0.45;
    return QPolygonF(QVector<QPointF> {tip,
        tip + QPointF(std::cos(angle + spread) * size, -std::sin(angle + spread) * size),
        tip + QPointF(std::cos(angle - spread) * size, -std::sin(angle - spread) * size)});
}

void drawArrow(QPainter &painter, const QPainterPath &path)
{
    if (path.isEmpty())
        return;
    painter.save();
    painter.setBrush(Qt::NoBrush);
    painter.drawPath(path);
    painter.restore();
    const QPointF end = path.pointAtPercent(1.0);
    const QPointF before = path.pointAtPercent(0.995);
    painter.setBrush(painter.pen().color());
    painter.drawPolygon(arrowHead(end, before));
}

void drawFlow(QPainter &painter, const Flow &flow, const QPainterPath &path, const QFont &font)
{
    if (path.isEmpty())
        return;
    painter.setPen(QPen(diagram_palette::EntityOutlineColor, 2.0));
    painter.setBrush(Qt::NoBrush);
    const QPointF start = path.pointAtPercent(0.0);
    const QPointF end = path.pointAtPercent(1.0);
    const QLineF axis(start, end);
    const double length = axis.length();
    const QPointF normal = length > 1e-9 ? QPointF(-axis.dy() / length, axis.dx() / length) : QPointF();
    painter.save();
    painter.translate(normal * 3.5);
    painter.drawPath(path);
    painter.restore();
    painter.save();
    painter.translate(normal * -3.5);
    painter.drawPath(path);
    painter.restore();
    painter.setBrush(diagram_palette::EntityOutlineColor);
    painter.drawPolygon(arrowHead(end, path.pointAtPercent(0.995), 12.0));
    if (flow.boundaryCheck() && flow.boundaryCheck()->minimum < 0.0) {
        const QPolygonF source = arrowHead(start, path.pointAtPercent(0.005), 12.0);
        if (source.size() == 3) {
            QPainterPath open(source[1]);
            open.lineTo(source[0]);
            open.lineTo(source[2]);
            painter.setBrush(Qt::NoBrush);
            painter.drawPath(open);
        }
    }
    const QPointF center = path.pointAtPercent(0.5);
    const QPointF before = path.pointAtPercent(0.499);
    const QPointF after = path.pointAtPercent(0.501);
    const QLineF tangent(before, after);
    if (tangent.length() > 1e-9) {
        const QPointF direction(tangent.dx() / tangent.length(), tangent.dy() / tangent.length());
        const QPointF across(-direction.y(), direction.x());
        painter.setBrush(diagram_palette::EntityFillColor);
        painter.drawPolygon(QPolygonF(QVector<QPointF> {center + across * 12.0 - direction * 10.0, center,
            center + across * 12.0 + direction * 10.0}));
        painter.drawPolygon(QPolygonF(QVector<QPointF> {center - across * 12.0 - direction * 10.0, center,
            center - across * 12.0 + direction * 10.0}));
    }
    painter.setFont(font);
    painter.setPen(diagram_palette::EntityTextColor);
    painter.drawText(QRectF(center + QPointF(-60.0, 16.0), QSizeF(120.0, 24.0)), Qt::AlignCenter,
        painter.fontMetrics().elidedText(flow.displayName(), Qt::ElideRight, 120));
}

void drawConnector(QPainter &painter, const Connector &connector, const QPainterPath &path, const QFont &font)
{
    painter.setPen(QPen(diagram_palette::ArrowOutlineColor, 1.4));
    drawArrow(painter, path);
    const QPointF center = path.pointAtPercent(0.5);
    painter.setFont(font);
    if (connector.polarity() != ConnectorPolarity::None) {
        painter.drawText(QRectF(center + QPointF(-10.0, -20.0), QSizeF(20.0, 20.0)), Qt::AlignCenter,
            connector.polarity() == ConnectorPolarity::Positive ? QStringLiteral("+") : QString(QChar(0x2212)));
    }
    if (connector.hasDelayMark()) {
        painter.drawLine(center + QPointF(-5.0, -7.0), center + QPointF(-5.0, 7.0));
        painter.drawLine(center + QPointF(5.0, -7.0), center + QPointF(5.0, 7.0));
    }
}

QPainterPath cloudPath(const QPointF &center)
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
    QTransform transform;
    transform.translate(center.x(), center.y());
    transform.scale(0.4, 0.4);
    return transform.map(path);
}

void drawVariable(QPainter &painter, const Document &document, const ModelElement &element,
    const ViewProjection &projection, const QRectF &rect)
{
    const QFont font = itemFont(projection);
    painter.setFont(font);
    painter.setPen(QPen(diagram_palette::EntityOutlineColor, 1.4));
    painter.setBrush(diagram_palette::EntityFillColor);
    if (element.kind() == ElementKind::Stock)
        painter.drawRect(rect);
    const QString parameter = parameterText(document, element);
    QRectF label = rect.adjusted(4.0, 0.0, -4.0, 0.0);
    if (!parameter.isEmpty())
        label.setHeight(QFontMetricsF(font).height() + 8.0);
    painter.setPen(document.isModelParameter(element.id()) ? diagram_palette::ModelParameterColor
        : diagram_palette::EntityTextColor);
    painter.drawText(label, Qt::AlignCenter, painter.fontMetrics().elidedText(element.displayName(),
        Qt::ElideRight, static_cast<int>(label.width())));
    if (!parameter.isEmpty()) {
        QRectF value = rect.adjusted(4.0, 0.0, -4.0, 0.0);
        value.setTop(label.bottom());
        painter.drawText(value, Qt::AlignCenter, parameter);
    }
}

void drawLoop(QPainter &painter, const LoopIdentifier &loop, const ViewProjection &projection)
{
    const QPointF center = point(projection.position);
    painter.setFont(itemFont(projection));
    painter.setPen(QPen(diagram_palette::EntityOutlineColor, 2.2));
    painter.setBrush(Qt::NoBrush);
    QPainterPath arc;
    arc.moveTo(center + QPointF(24.0 * qCos(qDegreesToRadians(30.0)), -24.0 * qSin(qDegreesToRadians(30.0))));
    arc.arcTo(QRectF(center - QPointF(24.0, 24.0), QSizeF(48.0, 48.0)), 30.0,
        loop.direction() == LoopDirection::Clockwise ? -300.0 : 300.0);
    painter.drawPath(arc);
    const QPointF tip = arc.currentPosition();
    painter.setBrush(diagram_palette::EntityOutlineColor);
    painter.drawPolygon(arrowHead(tip, arc.pointAtPercent(0.99), 10.0));
    const QChar letter = loop.loopKind() == LoopKind::Reinforcing ? QChar('R')
        : loop.loopKind() == LoopKind::Balancing ? QChar('B') : QChar('L');
    painter.drawText(QRectF(center + QPointF(-24.0, -20.0), QSizeF(48.0, 40.0)), Qt::AlignCenter,
        letter + QString::number(loop.serial()));
    painter.drawText(QRectF(center + QPointF(-60.0, 30.0), QSizeF(120.0, 30.0)), Qt::AlignCenter, loop.name());
}

void drawChart(QPainter &painter, const ChartDefinition &chart, const ViewProjection &projection, const QRectF &rect)
{
    Q_UNUSED(projection)
    painter.setPen(QPen(diagram_palette::EntityOutlineColor, 1.2));
    painter.setBrush(diagram_palette::EntityFillColor);
    painter.drawRect(rect);
    painter.drawText(QRectF(rect.topLeft() + QPointF(8.0, 6.0), QSizeF(rect.width() - 16.0, 26.0)),
        Qt::AlignCenter, chart.data().title);
    painter.setPen(QPen(diagram_palette::GridColor, 1.0));
    painter.drawLine(rect.left() + 40.0, rect.bottom() - 30.0, rect.right() - 15.0, rect.bottom() - 30.0);
    painter.drawLine(rect.left() + 40.0, rect.top() + 40.0, rect.left() + 40.0, rect.bottom() - 30.0);
}

void drawPanel(QPainter &painter, const Document &document, const SliderGroupDefinition &panel,
    const ViewProjection &projection, const QRectF &rect)
{
    painter.setFont(itemFont(projection));
    painter.setPen(QPen(diagram_palette::EntityOutlineColor, 1.2));
    painter.setBrush(diagram_palette::EntityFillColor);
    painter.drawRect(rect);
    const int count = panel.data().parameterIds.size();
    if (count == 0)
        return;
    const double rowHeight = (rect.height() - 10.0) / count;
    for (int index = 0; index < count; ++index) {
        const auto *parameter = dynamic_cast<const ModelElement *>(document.find(panel.data().parameterIds[index]));
        if (!parameter)
            continue;
        const QRectF row(rect.left() + 5.0, rect.top() + 5.0 + index * rowHeight, rect.width() - 10.0, rowHeight);
        painter.setPen(diagram_palette::EntityTextColor);
        painter.drawText(QRectF(row.topLeft(), QSizeF(row.width() * 0.65, row.height() / 2.0)),
            Qt::AlignLeft | Qt::AlignVCenter, parameter->displayName());
        painter.drawText(QRectF(row.topLeft() + QPointF(row.width() * 0.65, 0.0),
            QSizeF(row.width() * 0.35, row.height() / 2.0)), Qt::AlignRight | Qt::AlignVCenter,
            parameterText(document, *parameter));
        painter.setPen(QPen(diagram_palette::ArrowOutlineColor, 2.0));
        const double y = row.top() + row.height() * 0.75;
        painter.drawLine(row.left(), y, row.right(), y);
        painter.setBrush(diagram_palette::ModelParameterColor);
        painter.drawEllipse(QPointF(row.center().x(), y), 4.0, 4.0);
    }
}

bool selected(const DiagramRenderOptions &options, EntityId id)
{
    return options.elementIds.isEmpty() || options.elementIds.contains(id);
}

} // namespace

DiagramRenderResult renderDocument(const Document &document, const DiagramRenderOptions &options)
{
    DiagramRenderResult result;
    if (!hasView(document, options.viewId))
        return result;
    const ViewDefinition &view = document.view(options.viewId);
    QHash<EntityId, ViewProjection> projections;
    QHash<EntityId, QRectF> rectangles;
    QRectF bounds;
    for (const DocumentElement *element : view.projectedElements()) {
        const ViewProjection *projection = view.projection(element->id());
        if (!projection)
            continue;
        const LayerData *layer = view.findLayer(projection->layerId);
        if (layer && !layer->visible)
            continue;
        bool include = selected(options, element->id());
        if (!include && (element->kind() == ElementKind::Flow || element->kind() == ElementKind::Connector)
            && !options.elementIds.isEmpty()) {
            EntityId from = 0;
            EntityId to = 0;
            if (const auto *flow = dynamic_cast<const Flow *>(element)) {
                from = flow->endpoints().from;
                to = flow->endpoints().to;
            } else {
                const auto &connector = static_cast<const Connector &>(*element);
                from = connector.from();
                to = connector.to();
            }
            include = options.elementIds.contains(from) && options.elementIds.contains(to);
        }
        if (!include)
            continue;
        projections.insert(element->id(), *projection);
        ++result.elementCount;
        if (element->kind() != ElementKind::Flow && element->kind() != ElementKind::Connector) {
            const QRectF rect = elementRect(document, *element, *projection).adjusted(-5.0, -7.0, 5.0, 15.0);
            rectangles.insert(element->id(), rect);
            bounds = bounds.isNull() ? rect : bounds.united(rect);
        }
    }
    QHash<EntityId, QPainterPath> routes;
    for (auto it = projections.constBegin(); it != projections.constEnd(); ++it) {
        const DocumentElement *element = document.find(it.key());
        EntityId from = 0;
        EntityId to = 0;
        Route route;
        if (const auto *flow = dynamic_cast<const Flow *>(element)) {
            from = flow->endpoints().from;
            to = flow->endpoints().to;
        } else if (const auto *connector = dynamic_cast<const Connector *>(element)) {
            from = connector->from();
            to = connector->to();
        } else {
            continue;
        }
        for (const EntityId endpoint : {from, to}) {
            if (rectangles.contains(endpoint))
                continue;
            const DocumentElement *endpointElement = document.find(endpoint);
            const ViewProjection *endpointProjection = view.projection(endpoint);
            const LayerData *layer = endpointProjection ? view.findLayer(endpointProjection->layerId) : nullptr;
            if (endpointElement && endpointProjection && (!layer || layer->visible)) {
                rectangles.insert(endpoint, elementRect(document, *endpointElement, *endpointProjection)
                    .adjusted(-5.0, -7.0, 5.0, 15.0));
            }
        }
        if (!rectangles.contains(from) || !rectangles.contains(to))
            continue;
        route = it.value().route;
        const QPainterPath path = routePath(route, rectangles[from], rectangles[to]);
        routes.insert(it.key(), path);
        const QRectF routeBounds = path.boundingRect().united(path.controlPointRect()).adjusted(-16.0, -16.0, 16.0, 40.0);
        bounds = bounds.isNull() ? routeBounds : bounds.united(routeBounds);
        ++result.routeCount;
    }
    if (!options.boundsOverride.isNull()) {
        bounds = options.boundsOverride;
    } else {
        if (bounds.isNull())
            bounds = QRectF(0.0, 0.0, 400.0, 300.0);
        bounds.adjust(-options.padding, -options.padding, options.padding, options.padding);
    }
    result.contentBounds = bounds;
    double scale = std::max(0.1, std::min(8.0, options.scale));
    if (options.width > 0)
        scale = options.width / bounds.width();
    if (options.height > 0)
        scale = std::min(scale, options.height / bounds.height());
    scale = std::min({scale, 16384.0 / bounds.width(), 16384.0 / bounds.height(),
        std::sqrt(64000000.0 / (bounds.width() * bounds.height()))});
    const int width = qMax(1, qCeil(bounds.width() * scale));
    const int height = qMax(1, qCeil(bounds.height() * scale));
    result.image = QImage(width, height, QImage::Format_RGB32);
    result.image.fill(result.image.isNull() ? Qt::white : options.background);
    if (result.image.isNull())
        return result;
    QPainter painter(&result.image);
    painter.setRenderHint(QPainter::Antialiasing);
    painter.setRenderHint(QPainter::TextAntialiasing);
    painter.scale(width / bounds.width(), height / bounds.height());
    painter.translate(-bounds.topLeft());
    QList<EntityId> routeIds = routes.keys();
    std::sort(routeIds.begin(), routeIds.end());
    for (const EntityId id : routeIds) {
        const DocumentElement *element = document.find(id);
        const ViewProjection &projection = projections[id];
        if (const auto *flow = dynamic_cast<const Flow *>(element))
            drawFlow(painter, *flow, routes[id], itemFont(projection));
        else if (const auto *connector = dynamic_cast<const Connector *>(element))
            drawConnector(painter, *connector, routes[id], itemFont(projection));
    }
    QList<EntityId> elementIds = projections.keys();
    std::sort(elementIds.begin(), elementIds.end());
    for (const EntityId id : elementIds) {
        const DocumentElement *element = document.find(id);
        if (element->kind() == ElementKind::Flow || element->kind() == ElementKind::Connector)
            continue;
        const ViewProjection &projection = projections[id];
        const QRectF rect = rectangles.value(element->id()).adjusted(5.0, 7.0, -5.0, -15.0);
        if (const auto *model = dynamic_cast<const ModelElement *>(element)) {
            drawVariable(painter, document, *model, projection, rect);
        } else if (element->kind() == ElementKind::Cloud) {
            painter.setPen(QPen(diagram_palette::EntityOutlineColor, 1.4));
            painter.setBrush(diagram_palette::EntityFillColor);
            painter.drawPath(cloudPath(point(projection.position)));
        } else if (const auto *comment = dynamic_cast<const Comment *>(element)) {
            painter.setPen(QPen(diagram_palette::EntityOutlineColor, 1.4));
            painter.setBrush(diagram_palette::CommentFillColor);
            const QRectF body(point(projection.position) + QPointF(-60.0, -25.0), QSizeF(120.0, 50.0));
            painter.drawRect(body);
            painter.setPen(diagram_palette::EntityTextColor);
            painter.setFont(itemFont(projection));
            painter.drawText(body, Qt::AlignCenter | Qt::TextWordWrap, comment->content());
        } else if (const auto *loop = dynamic_cast<const LoopIdentifier *>(element)) {
            drawLoop(painter, *loop, projection);
        } else if (const auto *chart = dynamic_cast<const ChartDefinition *>(element)) {
            drawChart(painter, *chart, projection, rect);
        } else if (const auto *panel = dynamic_cast<const SliderGroupDefinition *>(element)) {
            drawPanel(painter, document, *panel, projection, rect);
        }
    }
    return result;
}

bool writeImage(const QImage &image, const QString &path, const QString &format, int quality, QString *errorMessage)
{
    if (image.isNull()) {
        if (errorMessage)
            *errorMessage = QStringLiteral("The rendered image is empty.");
        return false;
    }
    QSaveFile file(path);
    if (!file.open(QIODevice::WriteOnly)) {
        if (errorMessage)
            *errorMessage = file.errorString();
        return false;
    }
    QImageWriter writer(&file, format.toLatin1());
    writer.setQuality(quality);
    if (!writer.write(image)) {
        if (errorMessage)
            *errorMessage = writer.errorString();
        return false;
    }
    if (!file.commit()) {
        if (errorMessage)
            *errorMessage = file.errorString();
        return false;
    }
    return true;
}

} // namespace qds::render
