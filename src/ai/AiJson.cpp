#include "AiJson.h"

#include <core/MissingValue.h>

#include <QJsonValue>
#include <QtMath>

#include <cmath>

using namespace qds::core;

namespace qds::ai {
namespace {

QJsonArray numbers(const QVector<double> &values)
{
    QJsonArray result;
    for (const double value : values)
        result.push_back(std::isfinite(value) ? QJsonValue(value) : QJsonValue::Null);
    return result;
}

QJsonArray strings(const QVector<QString> &values)
{
    QJsonArray result;
    for (const QString &value : values)
        result.push_back(value);
    return result;
}

QVector<double> numberVector(const QJsonValue &value)
{
    QVector<double> result;
    for (const QJsonValue &item : value.toArray())
        result.push_back(item.isNull() ? missingValue() : item.toDouble());
    return result;
}

QVector<QString> stringVector(const QJsonValue &value)
{
    QVector<QString> result;
    for (const QJsonValue &item : value.toArray())
        result.push_back(item.toString());
    return result;
}

QString kindName(ElementKind kind)
{
    switch (kind) {
    case ElementKind::Stock: return QStringLiteral("stock");
    case ElementKind::Flow: return QStringLiteral("flow");
    case ElementKind::Variable: return QStringLiteral("variable");
    case ElementKind::Data: return QStringLiteral("data");
    case ElementKind::Lookup: return QStringLiteral("lookup");
    case ElementKind::Connector: return QStringLiteral("connector");
    case ElementKind::Cloud: return QStringLiteral("cloud");
    case ElementKind::Comment: return QStringLiteral("comment");
    case ElementKind::LoopIdentifier: return QStringLiteral("loop");
    case ElementKind::Chart: return QStringLiteral("chart");
    case ElementKind::SliderGroup: return QStringLiteral("parameter_panel");
    }
    return {};
}

std::optional<ElementKind> kindValue(const QString &name)
{
    if (name == QStringLiteral("stock")) return ElementKind::Stock;
    if (name == QStringLiteral("flow")) return ElementKind::Flow;
    if (name == QStringLiteral("variable")) return ElementKind::Variable;
    if (name == QStringLiteral("data")) return ElementKind::Data;
    if (name == QStringLiteral("lookup")) return ElementKind::Lookup;
    if (name == QStringLiteral("connector")) return ElementKind::Connector;
    if (name == QStringLiteral("cloud")) return ElementKind::Cloud;
    if (name == QStringLiteral("comment")) return ElementKind::Comment;
    if (name == QStringLiteral("loop")) return ElementKind::LoopIdentifier;
    if (name == QStringLiteral("chart")) return ElementKind::Chart;
    if (name == QStringLiteral("parameter_panel")) return ElementKind::SliderGroup;
    return std::nullopt;
}

QJsonObject lookupToJson(const LookupDefinition &lookup)
{
    const QString kind = lookup.kind() == LookupKind::Continuous ? QStringLiteral("continuous")
        : lookup.kind() == LookupKind::Extrapolate ? QStringLiteral("extrapolate") : QStringLiteral("discrete");
    return {{QStringLiteral("kind"), kind}, {QStringLiteral("x"), numbers(lookup.x())},
        {QStringLiteral("y"), numbers(lookup.y())}};
}

std::optional<LookupDefinition> lookupFromJson(const QJsonValue &value)
{
    if (value.isNull() || value.isUndefined())
        return std::nullopt;
    const QJsonObject object = value.toObject();
    const QString kindName = object.value(QStringLiteral("kind")).toString();
    const LookupKind kind = kindName == QStringLiteral("extrapolate") ? LookupKind::Extrapolate
        : kindName == QStringLiteral("discrete") ? LookupKind::Discrete : LookupKind::Continuous;
    return LookupDefinition::create(numberVector(object.value(QStringLiteral("x"))),
        numberVector(object.value(QStringLiteral("y"))), kind);
}

QJsonObject alternativesToJson(const LookupAlternatives &alternatives)
{
    QJsonArray choices;
    for (const LookupAlternative &choice : alternatives.choices()) {
        choices.push_back(QJsonObject {{QStringLiteral("choiceKey"), choice.choiceKey()},
            {QStringLiteral("displayName"), choice.displayName()},
            {QStringLiteral("definition"), lookupToJson(choice.definition())}});
    }
    return {{QStringLiteral("defaultChoiceKey"), alternatives.defaultChoiceKey()},
        {QStringLiteral("choices"), choices}};
}

std::optional<LookupAlternatives> alternativesFromJson(const QJsonValue &value)
{
    if (value.isNull() || value.isUndefined())
        return std::nullopt;
    const QJsonObject object = value.toObject();
    QVector<LookupAlternative> choices;
    for (const QJsonValue &item : object.value(QStringLiteral("choices")).toArray()) {
        const QJsonObject choice = item.toObject();
        const auto definition = lookupFromJson(choice.value(QStringLiteral("definition")));
        if (!definition)
            return std::nullopt;
        choices.push_back(LookupAlternative(choice.value(QStringLiteral("choiceKey")).toString(),
            choice.value(QStringLiteral("displayName")).toString(), *definition));
    }
    return LookupAlternatives::create(choices, object.value(QStringLiteral("defaultChoiceKey")).toString());
}

QJsonObject rangeToJson(const SimulationRange &range)
{
    return {{QStringLiteral("minimum"), range.minimum}, {QStringLiteral("maximum"), range.maximum},
        {QStringLiteral("step"), range.step}};
}

QJsonObject boundaryToJson(const BoundaryCheck &boundary)
{
    return {{QStringLiteral("enabled"), boundary.enabled},
        {QStringLiteral("minimum"), boundary.minimum},
        {QStringLiteral("maximum"), std::isfinite(boundary.maximum) ? QJsonValue(boundary.maximum) : QJsonValue::Null}};
}

QJsonArray shapeNumbers(const ArrayValue &array)
{
    QVector<double> shape;
    for (const std::size_t value : array.shape())
        shape.push_back(static_cast<double>(value));
    return numbers(shape);
}

QJsonValue axisRangeToJson(const std::optional<ChartDefinition::AxisRange> &value)
{
    if (!value)
        return QJsonValue::Null;
    return QJsonObject {{QStringLiteral("minimum"), value->minimum}, {QStringLiteral("maximum"), value->maximum}};
}

void axisRangeFromJson(const QJsonValue &value, std::optional<ChartDefinition::AxisRange> *target)
{
    if (!value.isObject())
        return;
    const QJsonObject object = value.toObject();
    *target = ChartDefinition::AxisRange {object.value(QStringLiteral("minimum")).toDouble(),
        object.value(QStringLiteral("maximum")).toDouble()};
}

QJsonObject rawSeriesToJson(const DataSeries &series)
{
    QJsonArray values;
    for (const Value &value : series.values()) {
        if (const auto *scalar = std::get_if<double>(&value)) {
            values.push_back(std::isfinite(*scalar) ? QJsonValue(*scalar) : QJsonValue::Null);
        } else {
            const ArrayValue &array = std::get<ArrayValue>(value);
            values.push_back(QJsonObject {{QStringLiteral("dimensions"), strings(array.dimensions())},
                {QStringLiteral("shape"), shapeNumbers(array)}, {QStringLiteral("values"), numbers(array.values())}});
        }
    }
    return {{QStringLiteral("times"), numbers(series.times())}, {QStringLiteral("values"), values}};
}

std::optional<DataSeries> rawSeriesFromJson(const QJsonValue &value)
{
    if (value.isNull() || value.isUndefined())
        return DataSeries {};
    const QJsonObject object = value.toObject();
    if (object.value(QStringLiteral("times")).toArray().isEmpty()
        && object.value(QStringLiteral("values")).toArray().isEmpty())
        return DataSeries {};
    QVector<Value> values;
    for (const QJsonValue &item : object.value(QStringLiteral("values")).toArray()) {
        if (item.isObject()) {
            const QJsonObject array = item.toObject();
            QVector<std::size_t> shape;
            for (const QJsonValue &dimension : array.value(QStringLiteral("shape")).toArray())
                shape.push_back(static_cast<std::size_t>(dimension.toInt()));
            values.push_back(ArrayValue(stringVector(array.value(QStringLiteral("dimensions"))), shape,
                numberVector(array.value(QStringLiteral("values")))));
        } else {
            values.push_back(item.isNull() ? missingValue() : item.toDouble());
        }
    }
    return DataSeries::create(numberVector(object.value(QStringLiteral("times"))), values);
}

QJsonObject routeToJson(const Route &route)
{
    QJsonArray points;
    for (const RoutePoint &point : route.controlPoints) {
        points.push_back(QJsonObject {{QStringLiteral("x"), point.relative.x}, {QStringLiteral("y"), point.relative.y},
            {QStringLiteral("automatic"), point.automatic}});
    }
    const QString mode = route.mode == RouteMode::Straight ? QStringLiteral("straight")
        : route.mode == RouteMode::Orthogonal ? QStringLiteral("orthogonal") : QStringLiteral("bezier");
    return {{QStringLiteral("mode"), mode}, {QStringLiteral("manual"), route.manual},
        {QStringLiteral("locked"), route.locked}, {QStringLiteral("controlPoints"), points}};
}

Route routeFromJson(const QJsonValue &value)
{
    const QJsonObject object = value.toObject();
    Route route;
    const QString mode = object.value(QStringLiteral("mode")).toString();
    route.mode = mode == QStringLiteral("orthogonal") ? RouteMode::Orthogonal
        : mode == QStringLiteral("bezier") ? RouteMode::Bezier : RouteMode::Straight;
    route.manual = object.value(QStringLiteral("manual")).toBool();
    route.locked = object.value(QStringLiteral("locked")).toBool();
    for (const QJsonValue &item : object.value(QStringLiteral("controlPoints")).toArray()) {
        const QJsonObject point = item.toObject();
        route.controlPoints.push_back({{point.value(QStringLiteral("x")).toDouble(),
            point.value(QStringLiteral("y")).toDouble()}, point.value(QStringLiteral("automatic")).toBool()});
    }
    return route;
}

QJsonObject chartToJson(const ChartDefinition::Data &data)
{
    return {{QStringLiteral("type"), data.type == ChartDefinition::Type::Graph ? QStringLiteral("graph") : QStringLiteral("causes_strip")},
        {QStringLiteral("seriesStyle"), data.seriesStyle == ChartDefinition::SeriesStyle::Line ? QStringLiteral("line")
            : data.seriesStyle == ChartDefinition::SeriesStyle::LinePoints ? QStringLiteral("line_points") : QStringLiteral("points")},
        {QStringLiteral("variableNameKey"), data.variableNameKey}, {QStringLiteral("title"), data.title},
        {QStringLiteral("width"), data.width}, {QStringLiteral("height"), data.height},
        {QStringLiteral("timeRange"), axisRangeToJson(data.timeRange)}, {QStringLiteral("valueRange"), axisRangeToJson(data.valueRange)}};
}

ChartDefinition::Data chartFromJson(const QJsonValue &value)
{
    const QJsonObject object = value.toObject();
    ChartDefinition::Data data;
    data.type = object.value(QStringLiteral("type")).toString() == QStringLiteral("causes_strip")
        ? ChartDefinition::Type::CausesStrip : ChartDefinition::Type::Graph;
    const QString style = object.value(QStringLiteral("seriesStyle")).toString();
    data.seriesStyle = style == QStringLiteral("points") ? ChartDefinition::SeriesStyle::Points
        : style == QStringLiteral("line_points") ? ChartDefinition::SeriesStyle::LinePoints : ChartDefinition::SeriesStyle::Line;
    data.variableNameKey = object.value(QStringLiteral("variableNameKey")).toString();
    data.title = object.value(QStringLiteral("title")).toString();
    data.width = object.value(QStringLiteral("width")).toDouble(data.width);
    data.height = object.value(QStringLiteral("height")).toDouble(data.height);
    axisRangeFromJson(object.value(QStringLiteral("timeRange")), &data.timeRange);
    axisRangeFromJson(object.value(QStringLiteral("valueRange")), &data.valueRange);
    return data;
}

QString interpolationName(DataInterpolationMode mode)
{
    switch (mode) {
    case DataInterpolationMode::Interpolate: return QStringLiteral("interpolate");
    case DataInterpolationMode::HoldBackward: return QStringLiteral("hold_backward");
    case DataInterpolationMode::LookForward: return QStringLiteral("look_forward");
    case DataInterpolationMode::Raw: return QStringLiteral("raw");
    }
    return {};
}

DataInterpolationMode interpolationValue(const QString &name)
{
    if (name == QStringLiteral("hold_backward")) return DataInterpolationMode::HoldBackward;
    if (name == QStringLiteral("look_forward")) return DataInterpolationMode::LookForward;
    if (name == QStringLiteral("raw")) return DataInterpolationMode::Raw;
    return DataInterpolationMode::Interpolate;
}

} // namespace

QString idString(quint64 id)
{
    return QString::number(id);
}

quint64 idValue(const QJsonValue &value)
{
    return value.isString() ? value.toString().toULongLong() : static_cast<quint64>(value.toDouble());
}

QJsonObject elementToJson(const ElementSnapshot &data)
{
    QJsonObject object {{QStringLiteral("elementId"), idString(data.id)}, {QStringLiteral("kind"), kindName(data.kind)},
        {QStringLiteral("displayName"), data.displayName}, {QStringLiteral("equation"), data.equation},
        {QStringLiteral("initialEquation"), data.initialEquation}, {QStringLiteral("dimensions"), strings(data.dimensions)},
        {QStringLiteral("unit"), data.unit}, {QStringLiteral("comment"), data.comment},
        {QStringLiteral("modelParameter"), data.modelParameter}, {QStringLiteral("content"), data.content},
        {QStringLiteral("dataInterpolation"), interpolationName(data.dataInterpolation)},
        {QStringLiteral("rawSeries"), rawSeriesToJson(data.rawSeries)},
        {QStringLiteral("from"), idString(data.from)}, {QStringLiteral("to"), idString(data.to)},
        {QStringLiteral("delayMark"), data.delayMark},
        {QStringLiteral("loopName"), data.loopName}, {QStringLiteral("loopSerial"), data.loopSerial}};
    object.insert(QStringLiteral("nameKey"), QString());
    QJsonArray equations;
    for (const ArrayElementEquation &equation : data.elementEquations) {
        QJsonArray indices;
        for (const std::size_t index : equation.indices)
            indices.push_back(static_cast<double>(index));
        equations.push_back(QJsonObject {{QStringLiteral("indices"), indices}, {QStringLiteral("equation"), equation.equation}});
    }
    object.insert(QStringLiteral("elementEquations"), equations);
    object.insert(QStringLiteral("lookup"), data.lookup ? QJsonValue(lookupToJson(*data.lookup)) : QJsonValue::Null);
    object.insert(QStringLiteral("lookupAlternatives"), data.lookupAlternatives ? QJsonValue(alternativesToJson(*data.lookupAlternatives)) : QJsonValue::Null);
    object.insert(QStringLiteral("parameterRange"), data.parameterRange ? QJsonValue(rangeToJson(*data.parameterRange)) : QJsonValue::Null);
    object.insert(QStringLiteral("boundaryCheck"), data.boundaryCheck ? QJsonValue(boundaryToJson(*data.boundaryCheck)) : QJsonValue::Null);
    object.insert(QStringLiteral("flowEndpoints"), QJsonObject {{QStringLiteral("from"), idString(data.flowEndpoints.from)},
        {QStringLiteral("to"), idString(data.flowEndpoints.to)}});
    object.insert(QStringLiteral("polarity"), data.polarity == ConnectorPolarity::Positive ? QStringLiteral("positive")
        : data.polarity == ConnectorPolarity::Negative ? QStringLiteral("negative") : QStringLiteral("none"));
    object.insert(QStringLiteral("loopKind"), data.loopKind == LoopKind::Reinforcing ? QStringLiteral("reinforcing")
        : data.loopKind == LoopKind::Balancing ? QStringLiteral("balancing") : QStringLiteral("generic"));
    object.insert(QStringLiteral("loopDirection"), data.loopDirection == LoopDirection::Clockwise
        ? QStringLiteral("clockwise") : QStringLiteral("counterclockwise"));
    object.insert(QStringLiteral("chartData"), chartToJson(data.chartData));
    QJsonArray parameters;
    for (const EntityId id : data.sliderGroupData.parameterIds)
        parameters.push_back(idString(id));
    object.insert(QStringLiteral("parameterPanelData"), QJsonObject {{QStringLiteral("parameterIds"), parameters},
        {QStringLiteral("width"), data.sliderGroupData.width}, {QStringLiteral("height"), data.sliderGroupData.height}});
    return object;
}

bool elementFromJson(const QJsonObject &object, ElementSnapshot *data, QString *error)
{
    const std::optional<ElementKind> kind = kindValue(object.value(QStringLiteral("kind")).toString());
    if (!kind) {
        if (error)
            *error = QStringLiteral("Unknown element kind.");
        return false;
    }
    data->id = idValue(object.value(QStringLiteral("elementId")));
    data->kind = *kind;
    data->displayName = object.value(QStringLiteral("displayName")).toString();
    data->equation = object.value(QStringLiteral("equation")).toString();
    data->initialEquation = object.value(QStringLiteral("initialEquation")).toString();
    data->dimensions = stringVector(object.value(QStringLiteral("dimensions")));
    for (const QJsonValue &item : object.value(QStringLiteral("elementEquations")).toArray()) {
        const QJsonObject equation = item.toObject();
        ArrayElementEquation target;
        for (const QJsonValue &index : equation.value(QStringLiteral("indices")).toArray())
            target.indices.push_back(static_cast<std::size_t>(index.toInt()));
        target.equation = equation.value(QStringLiteral("equation")).toString();
        data->elementEquations.push_back(std::move(target));
    }
    data->unit = object.value(QStringLiteral("unit")).toString();
    data->comment = object.value(QStringLiteral("comment")).toString();
    if (object.value(QStringLiteral("lookup")).isObject()) {
        data->lookup = lookupFromJson(object.value(QStringLiteral("lookup")));
        if (!data->lookup) {
            if (error) *error = QStringLiteral("Invalid inline Lookup.");
            return false;
        }
    }
    if (object.value(QStringLiteral("lookupAlternatives")).isObject()) {
        data->lookupAlternatives = alternativesFromJson(object.value(QStringLiteral("lookupAlternatives")));
        if (!data->lookupAlternatives) {
            if (error) *error = QStringLiteral("Invalid Lookup alternatives.");
            return false;
        }
    }
    data->modelParameter = object.value(QStringLiteral("modelParameter")).toBool();
    if (object.value(QStringLiteral("parameterRange")).isObject()) {
        const QJsonObject range = object.value(QStringLiteral("parameterRange")).toObject();
        data->parameterRange = SimulationRange {range.value(QStringLiteral("minimum")).toDouble(),
            range.value(QStringLiteral("maximum")).toDouble(), range.value(QStringLiteral("step")).toDouble()};
    }
    if (object.value(QStringLiteral("boundaryCheck")).isObject()) {
        const QJsonObject boundary = object.value(QStringLiteral("boundaryCheck")).toObject();
        const QJsonValue maximum = boundary.value(QStringLiteral("maximum"));
        data->boundaryCheck = BoundaryCheck {boundary.value(QStringLiteral("enabled")).toBool(),
            boundary.value(QStringLiteral("minimum")).toDouble(),
            maximum.isNull() ? std::numeric_limits<double>::infinity() : maximum.toDouble()};
    }
    data->dataInterpolation = interpolationValue(object.value(QStringLiteral("dataInterpolation")).toString());
    const auto series = rawSeriesFromJson(object.value(QStringLiteral("rawSeries")));
    if (!series) {
        if (error) *error = QStringLiteral("Invalid raw Data series.");
        return false;
    }
    data->rawSeries = *series;
    data->content = object.value(QStringLiteral("content")).toString();
    data->from = idValue(object.value(QStringLiteral("from")));
    data->to = idValue(object.value(QStringLiteral("to")));
    const QJsonObject endpoints = object.value(QStringLiteral("flowEndpoints")).toObject();
    data->flowEndpoints = {idValue(endpoints.value(QStringLiteral("from"))), idValue(endpoints.value(QStringLiteral("to")))};
    const QString polarity = object.value(QStringLiteral("polarity")).toString();
    data->polarity = polarity == QStringLiteral("positive") ? ConnectorPolarity::Positive
        : polarity == QStringLiteral("negative") ? ConnectorPolarity::Negative : ConnectorPolarity::None;
    data->delayMark = object.value(QStringLiteral("delayMark")).toBool();
    const QString loopKind = object.value(QStringLiteral("loopKind")).toString();
    data->loopKind = loopKind == QStringLiteral("reinforcing") ? LoopKind::Reinforcing
        : loopKind == QStringLiteral("balancing") ? LoopKind::Balancing : LoopKind::Generic;
    data->loopDirection = object.value(QStringLiteral("loopDirection")).toString() == QStringLiteral("counterclockwise")
        ? LoopDirection::CounterClockwise : LoopDirection::Clockwise;
    data->loopName = object.value(QStringLiteral("loopName")).toString();
    data->loopSerial = object.value(QStringLiteral("loopSerial")).toInt();
    data->chartData = chartFromJson(object.value(QStringLiteral("chartData")));
    const QJsonObject panel = object.value(QStringLiteral("parameterPanelData")).toObject();
    for (const QJsonValue &id : panel.value(QStringLiteral("parameterIds")).toArray())
        data->sliderGroupData.parameterIds.push_back(idValue(id));
    data->sliderGroupData.width = panel.value(QStringLiteral("width")).toDouble(data->sliderGroupData.width);
    data->sliderGroupData.height = panel.value(QStringLiteral("height")).toDouble(data->sliderGroupData.height);
    return true;
}

QJsonObject projectionToJson(const ElementViewSnapshot &data)
{
    return {{QStringLiteral("viewId"), idString(data.viewId)}, {QStringLiteral("elementId"), idString(data.elementId)},
        {QStringLiteral("x"), data.projection.position.x}, {QStringLiteral("y"), data.projection.position.y},
        {QStringLiteral("layerId"), idString(data.projection.layerId)},
        {QStringLiteral("fontFamily"), data.projection.font.family}, {QStringLiteral("fontPointSize"), data.projection.font.pointSize},
        {QStringLiteral("route"), routeToJson(data.projection.route)}};
}

bool projectionFromJson(const QJsonObject &object, ElementViewSnapshot *data, QString *error)
{
    Q_UNUSED(error)
    data->viewId = idValue(object.value(QStringLiteral("viewId")));
    data->elementId = idValue(object.value(QStringLiteral("elementId")));
    data->projection.position = {object.value(QStringLiteral("x")).toDouble(), object.value(QStringLiteral("y")).toDouble()};
    data->projection.layerId = idValue(object.value(QStringLiteral("layerId")));
    data->projection.font = {object.value(QStringLiteral("fontFamily")).toString(),
        object.value(QStringLiteral("fontPointSize")).toInt()};
    data->projection.route = routeFromJson(object.value(QStringLiteral("route")));
    return true;
}

QJsonObject simulationSettingsToJson(const SimulationSettings &settings)
{
    return {{QStringLiteral("initialTime"), settings.initialTime()}, {QStringLiteral("finalTime"), settings.finalTime()},
        {QStringLiteral("timeStep"), settings.timeStep()}, {QStringLiteral("savePeriod"), settings.savePeriod()},
        {QStringLiteral("integrationMethod"), settings.integrationMethod() == IntegrationMethod::Euler
            ? QStringLiteral("euler") : QStringLiteral("rk4")},
        {QStringLiteral("timeUnit"), settings.timeUnit()}, {QStringLiteral("savePerTimeStep"), settings.savePerTimeStep()}};
}

bool simulationSettingsFromJson(const QJsonObject &object, SimulationSettings *settings, QString *error)
{
    *settings = SimulationSettings(object.value(QStringLiteral("initialTime")).toDouble(),
        object.value(QStringLiteral("finalTime")).toDouble(), object.value(QStringLiteral("timeStep")).toDouble(),
        object.value(QStringLiteral("savePeriod")).toDouble(),
        object.value(QStringLiteral("integrationMethod")).toString() == QStringLiteral("rk4")
            ? IntegrationMethod::RungeKutta4 : IntegrationMethod::Euler,
        object.value(QStringLiteral("timeUnit")).toString(), object.value(QStringLiteral("savePerTimeStep")).toBool());
    if (!settings->isValid()) {
        if (error) *error = QStringLiteral("Invalid simulation settings.");
        return false;
    }
    return true;
}

QJsonObject interactiveSettingsToJson(const InteractiveSimulationSettings &settings)
{
    return {{QStringLiteral("checkpointInterval"), static_cast<double>(settings.checkpointIntervalSteps())}};
}

namespace {

QString distributionName(DistributionKind kind)
{
    switch (kind) {
    case DistributionKind::Fixed: return QStringLiteral("fixed");
    case DistributionKind::Uniform: return QStringLiteral("uniform");
    case DistributionKind::Normal: return QStringLiteral("normal");
    case DistributionKind::Lognormal: return QStringLiteral("lognormal");
    case DistributionKind::Exponential: return QStringLiteral("exponential");
    case DistributionKind::Gamma: return QStringLiteral("gamma");
    case DistributionKind::Weibull: return QStringLiteral("weibull");
    case DistributionKind::Beta: return QStringLiteral("beta");
    case DistributionKind::Triangular: return QStringLiteral("triangular");
    case DistributionKind::Pareto: return QStringLiteral("pareto");
    case DistributionKind::BoundedPowerLaw: return QStringLiteral("bounded_power_law");
    case DistributionKind::Binomial: return QStringLiteral("binomial");
    case DistributionKind::NegativeBinomial: return QStringLiteral("negative_binomial");
    case DistributionKind::Poisson: return QStringLiteral("poisson");
    case DistributionKind::FrequencyTable: return QStringLiteral("frequency_table");
    case DistributionKind::Ecdf: return QStringLiteral("ecdf");
    case DistributionKind::PiecewisePdf: return QStringLiteral("piecewise_pdf");
    }
    return {};
}

DistributionKind distributionKind(const QString &name)
{
    if (name == QStringLiteral("uniform")) return DistributionKind::Uniform;
    if (name == QStringLiteral("normal")) return DistributionKind::Normal;
    if (name == QStringLiteral("lognormal")) return DistributionKind::Lognormal;
    if (name == QStringLiteral("exponential")) return DistributionKind::Exponential;
    if (name == QStringLiteral("gamma")) return DistributionKind::Gamma;
    if (name == QStringLiteral("weibull")) return DistributionKind::Weibull;
    if (name == QStringLiteral("beta")) return DistributionKind::Beta;
    if (name == QStringLiteral("triangular")) return DistributionKind::Triangular;
    if (name == QStringLiteral("pareto")) return DistributionKind::Pareto;
    if (name == QStringLiteral("bounded_power_law")) return DistributionKind::BoundedPowerLaw;
    if (name == QStringLiteral("binomial")) return DistributionKind::Binomial;
    if (name == QStringLiteral("negative_binomial")) return DistributionKind::NegativeBinomial;
    if (name == QStringLiteral("poisson")) return DistributionKind::Poisson;
    if (name == QStringLiteral("frequency_table")) return DistributionKind::FrequencyTable;
    if (name == QStringLiteral("ecdf")) return DistributionKind::Ecdf;
    if (name == QStringLiteral("piecewise_pdf")) return DistributionKind::PiecewisePdf;
    return DistributionKind::Fixed;
}

QJsonObject distributionToJson(const DistributionSpec &spec)
{
    QJsonObject object {{QStringLiteral("kind"), distributionName(spec.kind)},
        {QStringLiteral("parameters"), numbers(spec.parameters)}};
    if (spec.table) {
        if (const auto *table = std::get_if<DistributionTable>(&*spec.table)) {
            object.insert(QStringLiteral("table"), QJsonObject {{QStringLiteral("source"), QStringLiteral("inline")},
                {QStringLiteral("x"), numbers(table->x)}, {QStringLiteral("y"), numbers(table->y)}});
        } else {
            object.insert(QStringLiteral("table"), QJsonObject {{QStringLiteral("source"), QStringLiteral("lookup")},
                {QStringLiteral("nameKey"), std::get<DistributionLookupReference>(*spec.table).nameKey}});
        }
    }
    object.insert(QStringLiteral("truncateMinimum"), spec.truncateMinimum ? QJsonValue(*spec.truncateMinimum) : QJsonValue::Null);
    object.insert(QStringLiteral("truncateMaximum"), spec.truncateMaximum ? QJsonValue(*spec.truncateMaximum) : QJsonValue::Null);
    return object;
}

DistributionSpec distributionFromJson(const QJsonObject &object)
{
    DistributionSpec spec;
    spec.kind = distributionKind(object.value(QStringLiteral("kind")).toString());
    spec.parameters = numberVector(object.value(QStringLiteral("parameters")));
    const QJsonObject table = object.value(QStringLiteral("table")).toObject();
    if (!table.isEmpty()) {
        if (table.value(QStringLiteral("source")).toString() == QStringLiteral("lookup")) {
            spec.table = DistributionLookupReference {table.value(QStringLiteral("nameKey")).toString()};
        } else {
            spec.table = DistributionTable {numberVector(table.value(QStringLiteral("x"))),
                numberVector(table.value(QStringLiteral("y")))};
        }
    }
    if (object.value(QStringLiteral("truncateMinimum")).isDouble())
        spec.truncateMinimum = object.value(QStringLiteral("truncateMinimum")).toDouble();
    if (object.value(QStringLiteral("truncateMaximum")).isDouble())
        spec.truncateMaximum = object.value(QStringLiteral("truncateMaximum")).toDouble();
    return spec;
}

} // namespace

QJsonObject monteCarloSettingsToJson(const MonteCarloSettings &settings)
{
    QJsonObject parameters;
    for (auto it = settings.parameters.constBegin(); it != settings.parameters.constEnd(); ++it)
        parameters.insert(it.key(), distributionToJson(it.value()));
    QJsonObject lookups;
    for (auto it = settings.lookupParameters.constBegin(); it != settings.lookupParameters.constEnd(); ++it) {
        QJsonObject item;
        if (const auto *fixed = std::get_if<FixedLookupChoice>(&it.value().source)) {
            item.insert(QStringLiteral("kind"), QStringLiteral("fixed"));
            item.insert(QStringLiteral("choiceKey"), fixed->choiceKey);
        } else {
            item.insert(QStringLiteral("kind"), QStringLiteral("weighted"));
            QJsonArray choices;
            for (const LookupChoiceWeight &choice : std::get<WeightedLookupChoices>(it.value().source)) {
                choices.push_back(QJsonObject {{QStringLiteral("choiceKey"), choice.choiceKey},
                    {QStringLiteral("weight"), choice.weight}});
            }
            item.insert(QStringLiteral("choices"), choices);
        }
        lookups.insert(it.key(), item);
    }
    return {{QStringLiteral("sampleCount"), settings.sampleCount}, {QStringLiteral("parameters"), parameters},
        {QStringLiteral("lookupParameters"), lookups}};
}

bool monteCarloSettingsFromJson(const QJsonObject &object, MonteCarloSettings *settings, QString *error)
{
    settings->sampleCount = object.value(QStringLiteral("sampleCount")).toInt();
    if (settings->sampleCount <= 0) {
        if (error) *error = QStringLiteral("Invalid Monte Carlo sample count.");
        return false;
    }
    const QJsonObject parameters = object.value(QStringLiteral("parameters")).toObject();
    for (auto it = parameters.constBegin(); it != parameters.constEnd(); ++it)
        settings->parameters.insert(it.key(), distributionFromJson(it.value().toObject()));
    const QJsonObject lookups = object.value(QStringLiteral("lookupParameters")).toObject();
    for (auto it = lookups.constBegin(); it != lookups.constEnd(); ++it) {
        const QJsonObject item = it.value().toObject();
        LookupChoiceDistributionSpec spec;
        if (item.value(QStringLiteral("kind")).toString() == QStringLiteral("weighted")) {
            WeightedLookupChoices choices;
            for (const QJsonValue &value : item.value(QStringLiteral("choices")).toArray()) {
                const QJsonObject choice = value.toObject();
                choices.push_back({choice.value(QStringLiteral("choiceKey")).toString(),
                    choice.value(QStringLiteral("weight")).toDouble()});
            }
            spec.source = choices;
        } else {
            spec.source = FixedLookupChoice {item.value(QStringLiteral("choiceKey")).toString()};
        }
        settings->lookupParameters.insert(it.key(), spec);
    }
    return true;
}

QJsonObject workspaceToJson(const io::Workspace &workspace)
{
    QJsonArray views;
    for (const io::ViewWorkspace &view : workspace.views) {
        views.push_back(QJsonObject {{QStringLiteral("viewId"), idString(view.viewId)},
            {QStringLiteral("hasViewport"), view.hasViewport}, {QStringLiteral("zoom"), view.zoom},
            {QStringLiteral("centerX"), view.center.x}, {QStringLiteral("centerY"), view.center.y},
            {QStringLiteral("hasScrollValues"), view.hasScrollValues}, {QStringLiteral("scrollX"), view.scrollX},
            {QStringLiteral("scrollY"), view.scrollY}});
    }
    return {{QStringLiteral("activeViewId"), idString(workspace.activeViewId)}, {QStringLiteral("views"), views},
        {QStringLiteral("customRunDirectory"), workspace.customRunDirectory},
        {QStringLiteral("runDirectory"), workspace.runDirectory}};
}

bool workspaceFromJson(const QJsonObject &object, io::Workspace *workspace, QString *error)
{
    Q_UNUSED(error)
    workspace->activeViewId = idValue(object.value(QStringLiteral("activeViewId")));
    workspace->views.clear();
    for (const QJsonValue &item : object.value(QStringLiteral("views")).toArray()) {
        const QJsonObject view = item.toObject();
        io::ViewWorkspace target;
        target.viewId = idValue(view.value(QStringLiteral("viewId")));
        target.hasViewport = view.value(QStringLiteral("hasViewport")).toBool();
        target.zoom = view.value(QStringLiteral("zoom")).toDouble(1.0);
        target.center = {view.value(QStringLiteral("centerX")).toDouble(), view.value(QStringLiteral("centerY")).toDouble()};
        target.hasScrollValues = view.value(QStringLiteral("hasScrollValues")).toBool();
        target.scrollX = view.value(QStringLiteral("scrollX")).toInt();
        target.scrollY = view.value(QStringLiteral("scrollY")).toInt();
        workspace->views.push_back(target);
    }
    workspace->customRunDirectory = object.value(QStringLiteral("customRunDirectory")).toBool();
    workspace->runDirectory = object.value(QStringLiteral("runDirectory")).toString();
    return true;
}

QJsonObject issueToJson(const ModelIssue &issue)
{
    const QString severity = issue.severity == IssueSeverity::Warning ? QStringLiteral("warning")
        : issue.severity == IssueSeverity::Note ? QStringLiteral("note") : QStringLiteral("error");
    return {{QStringLiteral("severity"), severity}, {QStringLiteral("code"), issue.code},
        {QStringLiteral("message"), issue.message}, {QStringLiteral("elementNameKey"), issue.elementNameKey},
        {QStringLiteral("symbolName"), issue.symbolName},
        {QStringLiteral("span"), QJsonObject {{QStringLiteral("begin"), issue.span.begin},
            {QStringLiteral("end"), issue.span.end}}}};
}

QJsonArray issuesToJson(const QVector<ModelIssue> &issues)
{
    QJsonArray result;
    for (const ModelIssue &issue : issues)
        result.push_back(issueToJson(issue));
    return result;
}

} // namespace qds::ai
