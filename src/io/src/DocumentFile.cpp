#include <io/DocumentFile.h>

#include <core/MissingValue.h>
#include <io/MdlFile.h>
#include <io/XmileFile.h>

#include "ZipContainer.h"

#include <QCoreApplication>
#include <QFile>
#include <QFileInfo>
#include <QSaveFile>
#include <QSet>
#include <QXmlStreamReader>
#include <QXmlStreamWriter>
#include <QtGlobal>

#include <algorithm>
#include <cmath>
#include <limits>
#include <unordered_map>
#include <unordered_set>
#include <utility>
#include <QVector>

namespace qds::io {
namespace {

using UidMap = std::unordered_map<quint64, core::EntityId>;

core::EntityId mappedId(const UidMap &uids, quint64 uid)
{
    const auto found = uids.find(uid);
    return found == uids.end() ? core::EntityId(0) : found->second;
}

QString translate(const char *text)
{
    return QCoreApplication::translate("DocumentFile", text);
}

void setError(QString *errorMessage, const QString &message)
{
    if (errorMessage)
        *errorMessage = message;
}

QByteArray makeZip(const QByteArray &xml)
{
    return detail::writeZipEntries({{QStringLiteral("document.xml"), xml, true}}, nullptr);
}

bool readZip(const QByteArray &archive, QByteArray &xml, QString *errorMessage)
{
    QHash<QString, QByteArray> entries;
    if (!detail::readZipEntries(archive, {QStringLiteral("document.xml")}, false, entries, errorMessage))
        return false;
    xml = entries.value(QStringLiteral("document.xml"));
    return true;
}

QString nativeKindTag(core::ElementKind kind)
{
    switch (kind) {
    case core::ElementKind::Stock:
        return QStringLiteral("stock");
    case core::ElementKind::Flow:
        return QStringLiteral("flow");
    case core::ElementKind::Variable:
        return QStringLiteral("variable");
    case core::ElementKind::Data:
        return QStringLiteral("data");
    case core::ElementKind::Lookup:
        return QStringLiteral("lookup");
    case core::ElementKind::Cloud:
        return QStringLiteral("cloud");
    case core::ElementKind::Comment:
        return QStringLiteral("comment");
    case core::ElementKind::Connector:
        return QStringLiteral("connector");
    case core::ElementKind::LoopIdentifier:
        return QStringLiteral("loop");
    case core::ElementKind::Chart:
        return QStringLiteral("chart");
    case core::ElementKind::SliderGroup:
        return QStringLiteral("sliderGroup");
    }
    return {};
}

core::ElementKind nativeKind(const QString &tag, bool &valid)
{
    valid = true;
    if (tag == QStringLiteral("stock"))
        return core::ElementKind::Stock;
    if (tag == QStringLiteral("flow"))
        return core::ElementKind::Flow;
    if (tag == QStringLiteral("variable"))
        return core::ElementKind::Variable;
    if (tag == QStringLiteral("data"))
        return core::ElementKind::Data;
    if (tag == QStringLiteral("lookup"))
        return core::ElementKind::Lookup;
    if (tag == QStringLiteral("cloud"))
        return core::ElementKind::Cloud;
    if (tag == QStringLiteral("comment"))
        return core::ElementKind::Comment;
    if (tag == QStringLiteral("connector"))
        return core::ElementKind::Connector;
    if (tag == QStringLiteral("loop"))
        return core::ElementKind::LoopIdentifier;
    if (tag == QStringLiteral("chart"))
        return core::ElementKind::Chart;
    if (tag == QStringLiteral("sliderGroup"))
        return core::ElementKind::SliderGroup;
    valid = false;
    return core::ElementKind::Stock;
}

void writeNativeChartRange(QXmlStreamWriter &writer, const QString &name, const core::ChartDefinition::AxisRange &range)
{
    writer.writeEmptyElement(name);
    writer.writeAttribute(QStringLiteral("min"), QString::number(range.minimum, 'g', 15));
    writer.writeAttribute(QStringLiteral("max"), QString::number(range.maximum, 'g', 15));
}

void writeNativeRoute(QXmlStreamWriter &writer, const core::Route &route)
{
    const QString mode = route.mode == core::RouteMode::Straight ? QStringLiteral("straight")
        : route.mode == core::RouteMode::Bezier ? QStringLiteral("bezier") : QStringLiteral("orthogonal");
    writer.writeAttribute(QStringLiteral("mode"), mode);
    writer.writeAttribute(QStringLiteral("manual"), QString::number(route.manual ? 1 : 0));
    writer.writeAttribute(QStringLiteral("locked"), QString::number(route.locked ? 1 : 0));
    for (const core::RoutePoint &point : route.controlPoints) {
        writer.writeStartElement(QStringLiteral("pt"));
        writer.writeAttribute(QStringLiteral("along"), QString::number(point.relative.x, 'g', 15));
        writer.writeAttribute(QStringLiteral("offset"), QString::number(point.relative.y, 'g', 15));
        writer.writeAttribute(QStringLiteral("automatic"), QString::number(point.automatic ? 1 : 0));
        writer.writeEndElement();
    }
}

void writeNativeFont(QXmlStreamWriter &writer, const core::FontStyle &font)
{
    if (!font.family.isEmpty())
        writer.writeAttribute(QStringLiteral("font-family"), (font.family));
    if (font.pointSize > 0)
        writer.writeAttribute(QStringLiteral("font-size"), QString::number(font.pointSize));
}

void writeNativeProjection(QXmlStreamWriter &writer, const core::ViewDefinition &view,
    const core::DocumentElement &element)
{
    const core::ViewProjection &projection = *view.projection(element.id());
    writer.writeAttribute(QStringLiteral("layer-id"), QString::number(projection.layerId));
    writer.writeAttribute(QStringLiteral("x"), QString::number(projection.position.x, 'g', 15));
    writer.writeAttribute(QStringLiteral("y"), QString::number(projection.position.y, 'g', 15));
    writeNativeFont(writer, projection.font);
    if (element.kind() == core::ElementKind::Flow || element.kind() == core::ElementKind::Connector)
        writeNativeRoute(writer, projection.route);
}

void writeNativeLayers(QXmlStreamWriter &writer, const core::ViewDefinition &view)
{
    writer.writeStartElement(QStringLiteral("layers"));
    for (const core::LayerData &layer : view.layers()) {
        writer.writeEmptyElement(QStringLiteral("layer"));
        writer.writeAttribute(QStringLiteral("uid"), QString::number(layer.id));
        writer.writeAttribute(QStringLiteral("name"), layer.name);
        writer.writeAttribute(QStringLiteral("visible"), QString::number(layer.visible ? 1 : 0));
        writer.writeAttribute(QStringLiteral("selectable"), QString::number(layer.selectable ? 1 : 0));
        writer.writeAttribute(QStringLiteral("locked"), QString::number(layer.locked ? 1 : 0));
    }
    writer.writeEndElement();
}

QString numberList(const QVector<double> &values)
{
    QStringList parts;
    for (double value : values)
        parts.push_back(core::isMissingValue(value) ? QStringLiteral(":NA:") : QString::number(value, 'g', 15));
    return parts.join(',');
}

QString boundaryNumber(double value)
{
    if (value == std::numeric_limits<double>::infinity())
        return QStringLiteral("inf");
    if (value == -std::numeric_limits<double>::infinity())
        return QStringLiteral("-inf");
    return QString::number(value, 'g', 17);
}

std::optional<double> parseBoundaryNumber(const QString &text, bool &valid)
{
    if (text.compare(QStringLiteral("inf"), Qt::CaseInsensitive) == 0) {
        valid = true;
        return std::numeric_limits<double>::infinity();
    }
    if (text.compare(QStringLiteral("-inf"), Qt::CaseInsensitive) == 0) {
        valid = true;
        return -std::numeric_limits<double>::infinity();
    }
    return text.toDouble(&valid);
}

std::optional<QVector<double>> parseNumberList(const QString &text)
{
    QVector<double> values;
    const QStringList parts = text.split(',', Qt::SkipEmptyParts);
    for (const QString &part : parts) {
        const QString token = part.trimmed();
        if (token.compare(QStringLiteral(":NA:"), Qt::CaseInsensitive) == 0) {
            values.push_back(core::missingValue());
            continue;
        }
        bool valid = false;
        const double value = token.toDouble(&valid);
        if (!valid)
            return std::nullopt;
        values.push_back(value);
    }
    return values;
}

QString dataModeName(core::DataInterpolationMode mode)
{
    switch (mode) {
    case core::DataInterpolationMode::Interpolate:
        return QStringLiteral("interpolate");
    case core::DataInterpolationMode::HoldBackward:
        return QStringLiteral("hold-backward");
    case core::DataInterpolationMode::LookForward:
        return QStringLiteral("look-forward");
    case core::DataInterpolationMode::Raw:
        return QStringLiteral("raw");
    }
    return {};
}

std::optional<core::DataInterpolationMode> dataMode(const QString &name)
{
    if (name == QStringLiteral("interpolate"))
        return core::DataInterpolationMode::Interpolate;
    if (name == QStringLiteral("hold-backward"))
        return core::DataInterpolationMode::HoldBackward;
    if (name == QStringLiteral("look-forward"))
        return core::DataInterpolationMode::LookForward;
    if (name == QStringLiteral("raw"))
        return core::DataInterpolationMode::Raw;
    return std::nullopt;
}

QString dataSampleText(const core::Value &value)
{
    if (const auto *scalar = std::get_if<double>(&value)) {
        if (core::isMissingValue(*scalar))
            return QStringLiteral(":NA:");
        return QString::number(*scalar, 'g', 15);
    }
    return numberList(std::get<core::ArrayValue>(value).values());
}

void writeNativeDataSeries(QXmlStreamWriter &writer, const core::DataSeries &series)
{
    writer.writeStartElement(QStringLiteral("series"));
    for (int index = 0; index < series.size(); ++index) {
        writer.writeStartElement(QStringLiteral("point"));
        writer.writeAttribute(QStringLiteral("time"), QString::number(series.times()[index], 'g', 15));
        writer.writeCharacters(dataSampleText(series.values()[index]));
        writer.writeEndElement();
    }
    writer.writeEndElement();
}

bool parseNativeDataSeries(QXmlStreamReader &reader, core::ElementSnapshot &data, const core::Document &document)
{
    QVector<double> times;
    QVector<core::Value> values;
    while (reader.readNext() != QXmlStreamReader::Invalid) {
        if (reader.isEndElement() && reader.name() == QStringLiteral("series")) {
            const auto series = core::DataSeries::create(std::move(times), std::move(values));
            if (!series)
                return false;
            data.rawSeries = *series;
            return true;
        }
        if (!reader.isStartElement())
            continue;
        if (reader.name() != QStringLiteral("point"))
            return false;
        bool validTime = false;
        const double time = reader.attributes().value(QStringLiteral("time")).toDouble(&validTime);
        if (!validTime)
            return false;
        const QString text = reader.readElementText().trimmed();
        core::Value value;
        if (data.dimensions.isEmpty() || text.compare(QStringLiteral(":NA:"), Qt::CaseInsensitive) == 0) {
            if (text.compare(QStringLiteral(":NA:"), Qt::CaseInsensitive) == 0) {
                value = core::missingValue();
            } else {
                bool validValue = false;
                const double scalar = text.toDouble(&validValue);
                if (!validValue)
                    return false;
                value = scalar;
            }
        } else {
            const auto items = parseNumberList(text);
            if (!items)
                return false;
            QVector<QString> normalizedDimensions;
            QVector<std::size_t> shape;
            for (const QString &name : data.dimensions) {
                const core::Dimension *dimension = document.findDimension(name);
                if (!dimension)
                    return false;
                normalizedDimensions.push_back(dimension->nameKey);
                shape.push_back(dimension->elements.size());
            }
            value = core::ArrayValue {normalizedDimensions, shape, *items};
        }
        times.push_back(time);
        values.push_back(std::move(value));
    }
    return false;
}

void writeNativeLookup(QXmlStreamWriter &writer, const core::LookupDefinition &lookup)
{
    writer.writeStartElement(QStringLiteral("lookup"));
    const QString kind = lookup.kind() == core::LookupKind::Continuous ? QStringLiteral("continuous")
        : lookup.kind() == core::LookupKind::Extrapolate ? QStringLiteral("extrapolate") : QStringLiteral("discrete");
    writer.writeAttribute(QStringLiteral("kind"), kind);
    writer.writeTextElement(QStringLiteral("x"), numberList(lookup.x()));
    writer.writeTextElement(QStringLiteral("y"), numberList(lookup.y()));
    writer.writeEndElement();
}

std::optional<core::LookupDefinition> parseNativeLookup(QXmlStreamReader &reader)
{
    const QString kindText = reader.attributes().value(QStringLiteral("kind")).toString();
    core::LookupKind kind = core::LookupKind::Continuous;
    if (kindText == QStringLiteral("extrapolate"))
        kind = core::LookupKind::Extrapolate;
    else if (kindText == QStringLiteral("discrete"))
        kind = core::LookupKind::Discrete;
    else if (!kindText.isEmpty() && kindText != QStringLiteral("continuous"))
        return std::nullopt;
    QVector<double> x;
    QVector<double> y;
    while (reader.readNext() != QXmlStreamReader::Invalid) {
        if (reader.isEndElement() && reader.name() == QStringLiteral("lookup"))
            break;
        if (!reader.isStartElement())
            continue;
        if (reader.name() == QStringLiteral("x")) {
            const auto values = parseNumberList(reader.readElementText());
            if (!values)
                return std::nullopt;
            x = *values;
        } else if (reader.name() == QStringLiteral("y")) {
            const auto values = parseNumberList(reader.readElementText());
            if (!values)
                return std::nullopt;
            y = *values;
        } else {
            reader.skipCurrentElement();
        }
    }
    return core::LookupDefinition::create(std::move(x), std::move(y), kind);
}

std::optional<core::LookupAlternative> parseNativeLookupAlternative(QXmlStreamReader &reader)
{
    const QString choiceKey = reader.attributes().value(QStringLiteral("key")).toString();
    const QString displayName = reader.attributes().value(QStringLiteral("name")).toString();
    std::optional<core::LookupDefinition> definition;
    while (reader.readNext() != QXmlStreamReader::Invalid) {
        if (reader.isEndElement() && reader.name() == QStringLiteral("alternative"))
            break;
        if (!reader.isStartElement())
            continue;
        if (reader.name() == QStringLiteral("lookup")) {
            if (definition)
                return std::nullopt;
            definition = parseNativeLookup(reader);
            if (!definition)
                return std::nullopt;
        } else {
            reader.skipCurrentElement();
        }
    }
    if (!definition)
        return std::nullopt;
    return core::LookupAlternative(choiceKey, displayName, std::move(*definition));
}

std::optional<core::LookupAlternatives> parseNativeLookupAlternatives(QXmlStreamReader &reader)
{
    const QString defaultChoiceKey = reader.attributes().value(QStringLiteral("default")).toString();
    QVector<core::LookupAlternative> choices;
    while (reader.readNext() != QXmlStreamReader::Invalid) {
        if (reader.isEndElement() && reader.name() == QStringLiteral("alternatives"))
            break;
        if (!reader.isStartElement())
            continue;
        if (reader.name() != QStringLiteral("alternative")) {
            reader.skipCurrentElement();
            continue;
        }
        auto choice = parseNativeLookupAlternative(reader);
        if (!choice)
            return std::nullopt;
        choices.push_back(std::move(*choice));
    }
    return core::LookupAlternatives::create(std::move(choices), defaultChoiceKey);
}

void writeNativeDimensions(QXmlStreamWriter &writer, const core::Document &document)
{
    if (document.dimensions().isEmpty())
        return;
    writer.writeStartElement(QStringLiteral("dimensions"));
    for (const core::Dimension &dimension : document.dimensions()) {
        writer.writeStartElement(QStringLiteral("dim"));
        writer.writeAttribute(QStringLiteral("name"), (dimension.displayName));
        if (dimension.elements.front().nameKey.isEmpty()) {
            writer.writeAttribute(QStringLiteral("size"), QString::number(dimension.elements.size()));
        } else {
            for (const core::DimensionElement &element : dimension.elements) {
                writer.writeStartElement(QStringLiteral("elem"));
                writer.writeAttribute(QStringLiteral("name"), (element.displayName));
                writer.writeEndElement();
            }
        }
        writer.writeEndElement();
    }
    writer.writeEndElement();
}

void writeNativeMacros(QXmlStreamWriter &writer, const core::Document &document)
{
    if (document.macros().isEmpty())
        return;
    writer.writeStartElement(QStringLiteral("macros"));
    for (const core::MacroDefinition &macro : document.macros()) {
        writer.writeStartElement(QStringLiteral("macro"));
        writer.writeAttribute(QStringLiteral("name"), macro.displayName());
        for (const core::MacroParameter &parameter : macro.parameters()) {
            writer.writeStartElement(QStringLiteral("parm"));
            writer.writeAttribute(QStringLiteral("name"), parameter.displayName());
            if (!parameter.defaultEquation().isEmpty())
                writer.writeAttribute(QStringLiteral("default"), parameter.defaultEquation());
            writer.writeEndElement();
        }
        for (const core::MacroOutput &output : macro.outputs()) {
            writer.writeStartElement(QStringLiteral("output"));
            writer.writeAttribute(QStringLiteral("name"), output.displayName());
            writer.writeEndElement();
        }
        for (const core::MacroEquation &equation : macro.equations()) {
            writer.writeStartElement(QStringLiteral("eqn"));
            writer.writeAttribute(QStringLiteral("target"), equation.displayName());
            writer.writeCharacters(equation.formula().source());
            writer.writeEndElement();
        }
        writer.writeEndElement();
    }
    writer.writeEndElement();
}

void writeNativeAssertions(QXmlStreamWriter &writer, const core::Document &document)
{
    writer.writeStartElement(QStringLiteral("assertions"));
    for (const core::ConditionalAssertion &assertion : document.assertions()) {
        writer.writeStartElement(QStringLiteral("assertion"));
        writer.writeAttribute(QStringLiteral("name"), assertion.displayName());
        writer.writeAttribute(QStringLiteral("enabled"), assertion.enabled() ? QStringLiteral("true") : QStringLiteral("false"));
        writer.writeTextElement(QStringLiteral("precondition"), assertion.precondition().source());
        for (const core::Formula &consequence : assertion.consequences())
            writer.writeTextElement(QStringLiteral("consequence"), consequence.source());
        writer.writeEndElement();
    }
    writer.writeEndElement();
}

void writeNativeArrayDefinition(QXmlStreamWriter &writer, const core::Document &document, const core::ModelElement &element)
{
    if (element.dimensions().isEmpty())
        return;
    writer.writeStartElement(QStringLiteral("dimensions"));
    for (const QString &name : element.dimensions()) {
        writer.writeStartElement(QStringLiteral("dim"));
        writer.writeAttribute(QStringLiteral("name"), (document.findDimensionByKey(name)->displayName));
        writer.writeEndElement();
    }
    writer.writeEndElement();
    for (const core::ArrayElementFormula &entry : element.elementEquations()) {
        writer.writeStartElement(QStringLiteral("element"));
        QStringList indices;
        for (std::size_t index : entry.indices())
            indices.append(QString::number(index + 1));
        writer.writeAttribute(QStringLiteral("subscript"), indices.join(','));
        writer.writeTextElement(QStringLiteral("eqn"), entry.equation());
        writer.writeEndElement();
    }
}

QString distributionKindName(core::DistributionKind kind)
{
    switch (kind) {
    case core::DistributionKind::Fixed: return QStringLiteral("fixed");
    case core::DistributionKind::Uniform: return QStringLiteral("uniform");
    case core::DistributionKind::Normal: return QStringLiteral("normal");
    case core::DistributionKind::Lognormal: return QStringLiteral("lognormal");
    case core::DistributionKind::Exponential: return QStringLiteral("exponential");
    case core::DistributionKind::Gamma: return QStringLiteral("gamma");
    case core::DistributionKind::Weibull: return QStringLiteral("weibull");
    case core::DistributionKind::Beta: return QStringLiteral("beta");
    case core::DistributionKind::Triangular: return QStringLiteral("triangular");
    case core::DistributionKind::Pareto: return QStringLiteral("pareto");
    case core::DistributionKind::BoundedPowerLaw: return QStringLiteral("bounded-power-law");
    case core::DistributionKind::Binomial: return QStringLiteral("binomial");
    case core::DistributionKind::NegativeBinomial: return QStringLiteral("negative-binomial");
    case core::DistributionKind::Poisson: return QStringLiteral("poisson");
    case core::DistributionKind::FrequencyTable: return QStringLiteral("frequency-table");
    case core::DistributionKind::Ecdf: return QStringLiteral("ecdf");
    case core::DistributionKind::PiecewisePdf: return QStringLiteral("piecewise-pdf");
    }
    return {};
}

void writeNativeMonteCarlo(QXmlStreamWriter &writer, const core::Document &document)
{
    const core::MonteCarloSettings &settings = document.monteCarloSettings();
    writer.writeStartElement(QStringLiteral("monte-carlo"));
    writer.writeAttribute(QStringLiteral("sample-count"), QString::number(settings.sampleCount));
    QStringList names = settings.parameters.keys();
    std::sort(names.begin(), names.end());
    for (const QString &name : names) {
        const core::DistributionSpec &spec = settings.parameters[name];
        writer.writeStartElement(QStringLiteral("parameter"));
        writer.writeAttribute(QStringLiteral("name"), name);
        writer.writeAttribute(QStringLiteral("kind"), distributionKindName(spec.kind));
        QStringList values;
        for (const double value : spec.parameters)
            values.push_back(QString::number(value, 'g', 17));
        writer.writeAttribute(QStringLiteral("values"), values.join(','));
        if (spec.truncateMinimum)
            writer.writeAttribute(QStringLiteral("truncate-min"), QString::number(*spec.truncateMinimum, 'g', 17));
        if (spec.truncateMaximum)
            writer.writeAttribute(QStringLiteral("truncate-max"), QString::number(*spec.truncateMaximum, 'g', 17));
        if (spec.table) {
            if (const auto *reference = std::get_if<core::DistributionLookupReference>(&*spec.table)) {
                writer.writeAttribute(QStringLiteral("lookup"), reference->nameKey);
            } else {
                const auto &table = std::get<core::DistributionTable>(*spec.table);
                QStringList x;
                QStringList y;
                for (int index = 0; index < table.x.size(); ++index) {
                    x.push_back(QString::number(table.x[index], 'g', 17));
                    y.push_back(QString::number(table.y[index], 'g', 17));
                }
                writer.writeAttribute(QStringLiteral("table-x"), x.join(','));
                writer.writeAttribute(QStringLiteral("table-y"), y.join(','));
            }
        }
        writer.writeEndElement();
    }
    QStringList lookupNames = settings.lookupParameters.keys();
    std::sort(lookupNames.begin(), lookupNames.end());
    for (const QString &name : lookupNames) {
        const core::LookupChoiceDistributionSpec &spec = settings.lookupParameters[name];
        writer.writeStartElement(QStringLiteral("lookup-parameter"));
        writer.writeAttribute(QStringLiteral("name"), name);
        if (const auto *fixed = std::get_if<core::FixedLookupChoice>(&spec.source)) {
            writer.writeAttribute(QStringLiteral("kind"), QStringLiteral("fixed"));
            writer.writeAttribute(QStringLiteral("choice"), fixed->choiceKey);
        } else {
            writer.writeAttribute(QStringLiteral("kind"), QStringLiteral("weighted"));
            for (const core::LookupChoiceWeight &choice : std::get<core::WeightedLookupChoices>(spec.source)) {
                writer.writeEmptyElement(QStringLiteral("choice"));
                writer.writeAttribute(QStringLiteral("key"), choice.choiceKey);
                writer.writeAttribute(QStringLiteral("weight"), QString::number(choice.weight, 'g', 17));
            }
        }
        writer.writeEndElement();
    }
    writer.writeEndElement();
}

QByteArray writeNativeXml(const core::Document &document, const Workspace &workspace)
{
    QByteArray output;
    QXmlStreamWriter writer(&output);
    writer.setAutoFormatting(true);
    writer.writeStartDocument();
    writer.writeStartElement(QStringLiteral("qds-document"));
    writer.writeAttribute(QStringLiteral("version"), QStringLiteral("2"));
    writeNativeDimensions(writer, document);
    writeNativeMacros(writer, document);
    writeNativeAssertions(writer, document);
    writer.writeStartElement(QStringLiteral("model"));
    for (const core::ModelElement &element : document.model().elements()) {
        writer.writeStartElement(nativeKindTag(element.kind()));
        writer.writeAttribute(QStringLiteral("uid"), QString::number(element.id()));
        writer.writeAttribute(QStringLiteral("name"), (element.displayName()));
        if (element.kind() == core::ElementKind::Stock || element.kind() == core::ElementKind::Variable
            || element.kind() == core::ElementKind::Flow || element.kind() == core::ElementKind::Lookup) {
            writer.writeAttribute(QStringLiteral("parameter"), element.isModelParameter()
                ? QStringLiteral("true") : QStringLiteral("false"));
        }
        if (const auto &range = element.parameterRange()) {
            writer.writeAttribute(QStringLiteral("range"),
                QStringLiteral("%1,%2,%3").arg(QString::number(range->minimum, 'g', 17),
                    QString::number(range->maximum, 'g', 17), QString::number(range->step, 'g', 17)));
        }
        if (element.kind() == core::ElementKind::Flow) {
            const auto &flow = static_cast<const core::Flow &>(element);
            writer.writeAttribute(QStringLiteral("from"), QString::number(flow.endpoints().from));
            writer.writeAttribute(QStringLiteral("to"), QString::number(flow.endpoints().to));
        }
        if (const auto *data = dynamic_cast<const core::DataVariable *>(&element))
            writer.writeAttribute(QStringLiteral("interpolation"), dataModeName(data->interpolationMode()));
        writeNativeArrayDefinition(writer, document, element);
        if (const auto *data = dynamic_cast<const core::DataVariable *>(&element))
            writeNativeDataSeries(writer, data->rawSeries());
        if (element.boundaryCheck()) {
            writer.writeEmptyElement(QStringLiteral("boundary"));
            writer.writeAttribute(QStringLiteral("enabled"), element.boundaryCheck()->enabled
                ? QStringLiteral("true") : QStringLiteral("false"));
            writer.writeAttribute(QStringLiteral("minimum"), boundaryNumber(element.boundaryCheck()->minimum));
            writer.writeAttribute(QStringLiteral("maximum"), boundaryNumber(element.boundaryCheck()->maximum));
        }
        if (const auto *lookup = dynamic_cast<const core::Lookup *>(&element)) {
            writer.writeStartElement(QStringLiteral("alternatives"));
            writer.writeAttribute(QStringLiteral("default"), lookup->alternatives().defaultChoiceKey());
            for (const core::LookupAlternative &choice : lookup->alternatives().choices()) {
                writer.writeStartElement(QStringLiteral("alternative"));
                writer.writeAttribute(QStringLiteral("key"), choice.choiceKey());
                writer.writeAttribute(QStringLiteral("name"), choice.displayName());
                writeNativeLookup(writer, choice.definition());
                writer.writeEndElement();
            }
            writer.writeEndElement();
        } else if (element.lookup()) {
            writeNativeLookup(writer, *element.lookup());
        }
        if (element.elementEquations().empty()) {
            if (element.kind() == core::ElementKind::Stock)
                writer.writeTextElement(QStringLiteral("initial"), static_cast<const core::Stock &>(element).initialEquation());
            else
                writer.writeTextElement(QStringLiteral("eqn"), (element.equation()));
        }
        if (!element.unit().isEmpty())
            writer.writeTextElement(QStringLiteral("units"), (element.unit()));
        if (!element.comment().isEmpty())
            writer.writeTextElement(QStringLiteral("doc"), (element.comment()));
        writer.writeEndElement();
    }
    for (const core::DocumentElement &element : document.elements()) {
        if (element.kind() != core::ElementKind::Cloud && element.kind() != core::ElementKind::Connector)
            continue;
        writer.writeStartElement(nativeKindTag(element.kind()));
        writer.writeAttribute(QStringLiteral("uid"), QString::number(element.id()));
        if (element.kind() == core::ElementKind::Connector) {
            const auto &connector = static_cast<const core::Connector &>(element);
            writer.writeAttribute(QStringLiteral("from"), QString::number(connector.from()));
            writer.writeAttribute(QStringLiteral("to"), QString::number(connector.to()));
            if (connector.polarity() == core::ConnectorPolarity::Positive)
                writer.writeAttribute(QStringLiteral("polarity"), QStringLiteral("+"));
            else if (connector.polarity() == core::ConnectorPolarity::Negative)
                writer.writeAttribute(QStringLiteral("polarity"), QStringLiteral("-"));
            if (connector.hasDelayMark())
                writer.writeAttribute(QStringLiteral("delay"), QStringLiteral("true"));
        }
        writer.writeEndElement();
    }
    writer.writeEndElement();

    const core::SimulationSettings &simulation = document.simulationSettings();
    writer.writeStartElement(QStringLiteral("simulation"));
    writer.writeAttribute(QStringLiteral("start"), QString::number(simulation.initialTime(), 'g', 15));
    writer.writeAttribute(QStringLiteral("stop"), QString::number(simulation.finalTime(), 'g', 15));
    writer.writeAttribute(QStringLiteral("dt"), QString::number(simulation.timeStep(), 'g', 15));
    writer.writeAttribute(QStringLiteral("save-interval"), QString::number(simulation.savePeriod(), 'g', 15));
    writer.writeAttribute(QStringLiteral("save-per-time-step"), simulation.savePerTimeStep() ? QStringLiteral("true") : QStringLiteral("false"));
    writer.writeAttribute(QStringLiteral("method"),
        simulation.integrationMethod() == core::IntegrationMethod::RungeKutta4 ? QStringLiteral("rk4") : QStringLiteral("euler"));
    writer.writeAttribute(QStringLiteral("time-unit"), simulation.timeUnit());
    writer.writeEndElement();
    const core::InteractiveSimulationSettings &interactive = document.interactiveSimulationSettings();
    writer.writeEmptyElement(QStringLiteral("interactive-simulation"));
    writer.writeAttribute(QStringLiteral("checkpoint-interval"), QString::number(interactive.checkpointIntervalSteps()));
    writeNativeMonteCarlo(writer, document);

    writer.writeStartElement(QStringLiteral("views"));
    for (const core::ViewDefinition *view : document.views()) {
        writer.writeStartElement(QStringLiteral("view"));
        writer.writeAttribute(QStringLiteral("uid"), QString::number(view->id()));
        writer.writeAttribute(QStringLiteral("name"), view->name());
        writer.writeAttribute(QStringLiteral("default-layer"), QString::number(view->defaultLayerId()));
        writeNativeLayers(writer, *view);
        QVector<const core::DocumentElement *> elements = view->projectedElements();
        std::sort(elements.begin(), elements.end(), [](const core::DocumentElement *left,
            const core::DocumentElement *right) { return left->id() < right->id(); });
        for (const core::DocumentElement *element : elements) {
            const bool owned = element->kind() == core::ElementKind::Comment
                || element->kind() == core::ElementKind::LoopIdentifier || element->kind() == core::ElementKind::Chart
                || element->kind() == core::ElementKind::SliderGroup;
            writer.writeStartElement(owned ? nativeKindTag(element->kind()) : QStringLiteral("projection"));
            writer.writeAttribute(owned ? QStringLiteral("uid") : QStringLiteral("ref"),
                QString::number(element->id()));
            writeNativeProjection(writer, *view, *element);
            if (element->kind() == core::ElementKind::Comment) {
                writer.writeCharacters(static_cast<const core::Comment &>(*element).content());
            } else if (element->kind() == core::ElementKind::LoopIdentifier) {
                const auto &loop = static_cast<const core::LoopIdentifier &>(*element);
                const QString kind = loop.loopKind() == core::LoopKind::Reinforcing ? QStringLiteral("reinforcing")
                    : loop.loopKind() == core::LoopKind::Balancing ? QStringLiteral("balancing") : QStringLiteral("generic");
                writer.writeAttribute(QStringLiteral("kind"), kind);
                writer.writeAttribute(QStringLiteral("direction"),
                    loop.direction() == core::LoopDirection::CounterClockwise ? QStringLiteral("counter-clockwise")
                                                                              : QStringLiteral("clockwise"));
                writer.writeAttribute(QStringLiteral("serial"), QString::number(loop.serial()));
                writer.writeCharacters(loop.name());
            } else if (element->kind() == core::ElementKind::Chart) {
                const auto &chart = static_cast<const core::ChartDefinition &>(*element).data();
                writer.writeAttribute(QStringLiteral("type"),
                    chart.type == core::ChartDefinition::Type::CausesStrip ? QStringLiteral("causes-strip")
                                                                          : QStringLiteral("graph"));
                writer.writeAttribute(QStringLiteral("series-style"),
                    chart.seriesStyle == core::ChartDefinition::SeriesStyle::Points ? QStringLiteral("points")
                        : chart.seriesStyle == core::ChartDefinition::SeriesStyle::LinePoints ? QStringLiteral("line-points")
                                                                                             : QStringLiteral("line"));
                writer.writeAttribute(QStringLiteral("title"), chart.title);
                writer.writeAttribute(QStringLiteral("width"), QString::number(chart.width, 'g', 15));
                writer.writeAttribute(QStringLiteral("height"), QString::number(chart.height, 'g', 15));
                if (!chart.variableNameKey.isEmpty()) {
                    writer.writeEmptyElement(QStringLiteral("var"));
                    writer.writeAttribute(QStringLiteral("key"), chart.variableNameKey);
                }
                if (chart.timeRange)
                    writeNativeChartRange(writer, QStringLiteral("time-range"), *chart.timeRange);
                if (chart.valueRange)
                    writeNativeChartRange(writer, QStringLiteral("value-range"), *chart.valueRange);
            } else if (element->kind() == core::ElementKind::SliderGroup) {
                const auto &group = static_cast<const core::SliderGroupDefinition &>(*element).data();
                writer.writeAttribute(QStringLiteral("width"), QString::number(group.width, 'g', 15));
                writer.writeAttribute(QStringLiteral("height"), QString::number(group.height, 'g', 15));
                for (const core::EntityId literal : group.parameterIds) {
                    writer.writeEmptyElement(QStringLiteral("parameter"));
                    writer.writeAttribute(QStringLiteral("ref"), QString::number(literal));
                }
            }
            writer.writeEndElement();
        }
        writer.writeEndElement();
    }
    writer.writeEndElement();

    writer.writeStartElement(QStringLiteral("workspace"));
    writer.writeAttribute(QStringLiteral("active-view"), QString::number(workspace.activeViewId));
    writer.writeAttribute(QStringLiteral("run-directory-mode"),
        workspace.customRunDirectory ? QStringLiteral("custom") : QStringLiteral("default"));
    writer.writeAttribute(QStringLiteral("run-directory"),
        workspace.customRunDirectory ? workspace.runDirectory : QString());
    for (const ViewWorkspace &view : workspace.views) {
        writer.writeStartElement(QStringLiteral("view"));
        writer.writeAttribute(QStringLiteral("ref"), QString::number(view.viewId));
        if (view.hasViewport) {
            writer.writeAttribute(QStringLiteral("zoom"), QString::number(view.zoom, 'g', 15));
            writer.writeAttribute(QStringLiteral("center-x"), QString::number(view.center.x, 'g', 15));
            writer.writeAttribute(QStringLiteral("center-y"), QString::number(view.center.y, 'g', 15));
        }
        if (view.hasScrollValues) {
            writer.writeAttribute(QStringLiteral("scroll-x"), QString::number(view.scrollX));
            writer.writeAttribute(QStringLiteral("scroll-y"), QString::number(view.scrollY));
        }
        writer.writeEndElement();
    }
    writer.writeEndElement();
    writer.writeEndElement();
    writer.writeEndDocument();
    return output;
}

struct NativeRecord {
    quint64 uid = 0;
    core::ElementSnapshot data;
    core::ViewProjection projection;
    bool hasProjection = true;
    quint8 legacyHideLevel = 0;
    bool legacyHideExact = false;
};

bool parseNativeDimensions(QXmlStreamReader &reader, core::Document &document)
{
    while (reader.readNext() != QXmlStreamReader::Invalid) {
        if (reader.isEndElement() && reader.name() == QStringLiteral("dimensions"))
            return true;
        if (!reader.isStartElement() || reader.name() != QStringLiteral("dim")) {
            continue;
        }
        const QString name = reader.attributes().value(QStringLiteral("name")).toString();
        bool sizeOk = false;
        const int size = reader.attributes().value(QStringLiteral("size")).toInt(&sizeOk);
        QStringList elements;
        bool invalid = false;
        while (reader.readNext() != QXmlStreamReader::Invalid) {
            if (reader.isEndElement() && reader.name() == QStringLiteral("dim"))
                break;
            if (reader.isStartElement() && reader.name() == QStringLiteral("elem")) {
                elements.append(reader.attributes().value(QStringLiteral("name")).toString());
                reader.skipCurrentElement();
            }
        }
        if (elements.isEmpty()) {
            if (sizeOk && size > 0)
                invalid = !document.defineDimension(name, static_cast<std::size_t>(size));
            else
                invalid = true;
        } else {
            QVector<QString> names;
            for (const QString &element : elements)
                names.push_back(element);
            invalid = sizeOk || !document.defineDimension(name, names);
        }
        if (invalid)
            return false;
    }
    return false;
}

bool parseNativeMacros(QXmlStreamReader &reader, core::Document &document)
{
    while (reader.readNext() != QXmlStreamReader::Invalid) {
        if (reader.isEndElement() && reader.name() == QStringLiteral("macros"))
            return true;
        if (!reader.isStartElement() || reader.name() != QStringLiteral("macro"))
            continue;
        core::MacroDefinitionData macro;
        macro.displayName = reader.attributes().value(QStringLiteral("name")).toString();
        while (reader.readNext() != QXmlStreamReader::Invalid) {
            if (reader.isEndElement() && reader.name() == QStringLiteral("macro"))
                break;
            if (!reader.isStartElement())
                continue;
            if (reader.name() == QStringLiteral("parm")) {
                core::MacroParameterData parameter;
                parameter.displayName = reader.attributes().value(QStringLiteral("name")).toString();
                parameter.defaultEquation = reader.attributes().value(QStringLiteral("default")).toString();
                macro.parameters.push_back(std::move(parameter));
                reader.skipCurrentElement();
            } else if (reader.name() == QStringLiteral("output")) {
                core::MacroOutputData output;
                output.displayName = reader.attributes().value(QStringLiteral("name")).toString();
                macro.outputs.push_back(std::move(output));
                reader.skipCurrentElement();
            } else if (reader.name() == QStringLiteral("eqn")) {
                macro.equations.push_back({reader.attributes().value(QStringLiteral("target")).toString(),
                    reader.readElementText()});
            } else {
                reader.skipCurrentElement();
            }
        }
        if (!document.defineMacro(std::move(macro)))
            return false;
    }
    return false;
}

bool parseNativeAssertions(QXmlStreamReader &reader, QVector<core::ConditionalAssertionData> &assertions)
{
    while (reader.readNext() != QXmlStreamReader::Invalid) {
        if (reader.isEndElement() && reader.name() == QStringLiteral("assertions"))
            return true;
        if (!reader.isStartElement())
            continue;
        if (reader.name() != QStringLiteral("assertion"))
            return false;
        core::ConditionalAssertionData assertion;
        assertion.displayName = reader.attributes().value(QStringLiteral("name")).toString();
        const QString enabled = reader.attributes().value(QStringLiteral("enabled")).toString();
        if (enabled == QStringLiteral("true") || enabled == QStringLiteral("1"))
            assertion.enabled = true;
        else if (enabled == QStringLiteral("false") || enabled == QStringLiteral("0"))
            assertion.enabled = false;
        else
            return false;
        bool preconditionSeen = false;
        while (reader.readNext() != QXmlStreamReader::Invalid) {
            if (reader.isEndElement() && reader.name() == QStringLiteral("assertion"))
                break;
            if (!reader.isStartElement())
                continue;
            if (reader.name() == QStringLiteral("precondition") && !preconditionSeen) {
                assertion.precondition = reader.readElementText();
                preconditionSeen = true;
            } else if (reader.name() == QStringLiteral("consequence")) {
                assertion.consequences.push_back(reader.readElementText());
            } else {
                return false;
            }
        }
        if (!preconditionSeen || assertion.consequences.isEmpty())
            return false;
        assertions.push_back(std::move(assertion));
    }
    return false;
}

bool parseNativeVariableDimensions(QXmlStreamReader &reader, QVector<QString> &dimensions)
{
    while (reader.readNext() != QXmlStreamReader::Invalid) {
        if (reader.isEndElement() && reader.name() == QStringLiteral("dimensions"))
            return !dimensions.isEmpty();
        if (reader.isStartElement() && reader.name() == QStringLiteral("dim")) {
            dimensions.push_back(reader.attributes().value(QStringLiteral("name")).toString());
            reader.skipCurrentElement();
        }
    }
    return false;
}

bool parseNativeArrayElement(QXmlStreamReader &reader, core::ArrayElementEquation &entry)
{
    const QStringList indices = reader.attributes().value(QStringLiteral("subscript")).toString().split(',');
    if (indices.isEmpty())
        return false;
    for (const QString &text : indices) {
        bool ok = false;
        const int index = text.toInt(&ok);
        if (!ok || index <= 0)
            return false;
        entry.indices.push_back(static_cast<std::size_t>(index - 1));
    }
    bool foundEquation = false;
    while (reader.readNext() != QXmlStreamReader::Invalid) {
        if (reader.isEndElement() && reader.name() == QStringLiteral("element"))
            return foundEquation;
        if (reader.isStartElement() && reader.name() == QStringLiteral("eqn")) {
            if (foundEquation)
                return false;
            entry.equation = reader.readElementText();
            foundEquation = true;
        } else if (reader.isStartElement()) {
            reader.skipCurrentElement();
        }
    }
    return false;
}

bool parseNativeChartRange(QXmlStreamReader &reader, core::ChartDefinition::AxisRange &range)
{
    bool minimumOk = false;
    bool maximumOk = false;
    range.minimum = reader.attributes().value(QStringLiteral("min")).toDouble(&minimumOk);
    range.maximum = reader.attributes().value(QStringLiteral("max")).toDouble(&maximumOk);
    reader.skipCurrentElement();
    return minimumOk && maximumOk && !reader.hasError();
}

bool parseNativeElement(QXmlStreamReader &reader, NativeRecord &record, const core::Document &document,
    bool requireProjection = true)
{
    const QString tag = reader.name().toString();
    bool validKind = false;
    record.data.kind = nativeKind(tag, validKind);
    record.projection.layerId = core::kDefaultLayerId;
    record.hasProjection = requireProjection;
    if (!validKind)
        return false;
    const QXmlStreamAttributes attributes = reader.attributes();
    if (!requireProjection) {
        const QStringList layoutAttributes {QStringLiteral("x"), QStringLiteral("y"), QStringLiteral("font-family"),
            QStringLiteral("font-size"), QStringLiteral("projected"), QStringLiteral("layer-id"), QStringLiteral("mode"),
            QStringLiteral("manual"), QStringLiteral("locked"), QStringLiteral("hide-level"), QStringLiteral("hide-exact")};
        for (const QString &name : layoutAttributes) {
            if (attributes.hasAttribute(name))
                return false;
        }
        record.projection.layerId = 0;
    }
    bool uidOk = false;
    record.uid = attributes.value(QStringLiteral("uid")).toULongLong(&uidOk);
    bool xOk = false;
    bool yOk = false;
    if (requireProjection) {
        record.projection.position = {attributes.value(QStringLiteral("x")).toDouble(&xOk),
            attributes.value(QStringLiteral("y")).toDouble(&yOk)};
    }
    if (!uidOk || record.uid == 0 || (requireProjection && (!xOk || !yOk)))
        return false;
    record.data.displayName = attributes.value(QStringLiteral("name")).toString();
    const QString parameter = attributes.value(QStringLiteral("parameter")).toString();
    if (!parameter.isEmpty()) {
        if ((record.data.kind != core::ElementKind::Stock && record.data.kind != core::ElementKind::Variable
                && record.data.kind != core::ElementKind::Flow && record.data.kind != core::ElementKind::Lookup)
            || (parameter != QStringLiteral("true") && parameter != QStringLiteral("false")
                && parameter != QStringLiteral("1") && parameter != QStringLiteral("0"))) {
            return false;
        }
        record.data.modelParameter = parameter == QStringLiteral("true") || parameter == QStringLiteral("1");
    }
    if (attributes.hasAttribute(QStringLiteral("range"))) {
        const QStringList fields = attributes.value(QStringLiteral("range")).toString().split(',');
        if (fields.size() != 3)
            return false;
        bool minimumOk = false;
        bool maximumOk = false;
        bool stepOk = false;
        const double minimum = fields[0].toDouble(&minimumOk);
        const double maximum = fields[1].toDouble(&maximumOk);
        const double step = fields[2].toDouble(&stepOk);
        if (!minimumOk || !maximumOk || !stepOk)
            return false;
        record.data.parameterRange = core::SimulationRange {minimum, maximum, step};
    }
    record.projection.font.family = attributes.value(QStringLiteral("font-family")).toString();
    if (attributes.hasAttribute(QStringLiteral("projected"))) {
        const QString projected = attributes.value(QStringLiteral("projected")).toString();
        if (projected != QStringLiteral("0") && projected != QStringLiteral("1"))
            return false;
        record.hasProjection = projected == QStringLiteral("1");
    }
    if (!record.hasProjection)
        record.projection.layerId = 0;
    if (attributes.hasAttribute(QStringLiteral("layer-id"))) {
        bool layerOk = false;
        record.projection.layerId = attributes.value(QStringLiteral("layer-id")).toULongLong(&layerOk);
        if (!layerOk || record.projection.layerId == 0 || !record.hasProjection)
            return false;
    }
    if (attributes.hasAttribute(QStringLiteral("font-size"))) {
        bool fontSizeOk = false;
        record.projection.font.pointSize = attributes.value(QStringLiteral("font-size")).toInt(&fontSizeOk);
        if (!fontSizeOk || record.projection.font.pointSize <= 0)
            return false;
    }
    if (attributes.hasAttribute(QStringLiteral("hide-level"))) {
        bool levelOk = false;
        const int level = attributes.value(QStringLiteral("hide-level")).toInt(&levelOk);
        if (!levelOk || level < 1 || level > 16)
            return false;
        record.legacyHideLevel = static_cast<quint8>(level);
    }
    if (attributes.hasAttribute(QStringLiteral("hide-exact"))) {
        const QString exact = attributes.value(QStringLiteral("hide-exact")).toString();
        if (exact != QStringLiteral("0") && exact != QStringLiteral("1"))
            return false;
        record.legacyHideExact = exact == QStringLiteral("1");
    }
    if (attributes.hasAttribute(QStringLiteral("interpolation"))) {
        if (record.data.kind != core::ElementKind::Data)
            return false;
        const auto parsedMode = dataMode(attributes.value(QStringLiteral("interpolation")).toString());
        if (!parsedMode)
            return false;
        record.data.dataInterpolation = *parsedMode;
    }
    const quint64 from = attributes.value(QStringLiteral("from")).toULongLong();
    const quint64 to = attributes.value(QStringLiteral("to")).toULongLong();
    record.data.flowEndpoints = {from, to};
    record.data.from = from;
    record.data.to = to;
    if (record.data.kind == core::ElementKind::Connector) {
        const QString polarity = attributes.value(QStringLiteral("polarity")).toString();
        if (polarity == QStringLiteral("+"))
            record.data.polarity = core::ConnectorPolarity::Positive;
        else if (polarity == QStringLiteral("-"))
            record.data.polarity = core::ConnectorPolarity::Negative;
        else if (!polarity.isEmpty())
            return false;
        const QString delay = attributes.value(QStringLiteral("delay")).toString();
        if (delay == QStringLiteral("true"))
            record.data.delayMark = true;
        else if (!delay.isEmpty())
            return false;
    }
    record.projection.route.mode = record.data.kind == core::ElementKind::Flow
        ? core::RouteMode::Straight
        : core::RouteMode::Bezier;
    const QString mode = attributes.value(QStringLiteral("mode")).toString();
    if (mode == QStringLiteral("straight"))
        record.projection.route.mode = core::RouteMode::Straight;
    else if (mode == QStringLiteral("bezier"))
        record.projection.route.mode = core::RouteMode::Bezier;
    record.projection.route.manual = attributes.value(QStringLiteral("manual")).toInt() != 0;
    record.projection.route.locked = attributes.value(QStringLiteral("locked")).toInt() != 0;
    if (record.data.kind == core::ElementKind::LoopIdentifier) {
        const QString kind = attributes.value(QStringLiteral("kind")).toString();
        if (kind == QStringLiteral("generic"))
            record.data.loopKind = core::LoopKind::Generic;
        else if (kind == QStringLiteral("reinforcing"))
            record.data.loopKind = core::LoopKind::Reinforcing;
        else if (kind == QStringLiteral("balancing"))
            record.data.loopKind = core::LoopKind::Balancing;
        else
            return false;
        const QString direction = attributes.value(QStringLiteral("direction")).toString();
        if (direction == QStringLiteral("clockwise"))
            record.data.loopDirection = core::LoopDirection::Clockwise;
        else if (direction == QStringLiteral("counter-clockwise"))
            record.data.loopDirection = core::LoopDirection::CounterClockwise;
        else
            return false;
        bool serialOk = false;
        record.data.loopSerial = attributes.value(QStringLiteral("serial")).toInt(&serialOk);
        if (!serialOk || record.data.loopSerial <= 0)
            return false;
        record.data.loopName = reader.readElementText(QXmlStreamReader::IncludeChildElements);
        return !reader.hasError();
    }
    if (record.data.kind == core::ElementKind::Chart) {
        auto &chart = record.data.chartData;
        const QString type = attributes.value(QStringLiteral("type")).toString();
        if (type.isEmpty() || type == QStringLiteral("graph"))
            chart.type = core::ChartDefinition::Type::Graph;
        else if (type == QStringLiteral("causes-strip"))
            chart.type = core::ChartDefinition::Type::CausesStrip;
        else
            return false;
        const QString seriesStyle = attributes.value(QStringLiteral("series-style")).toString();
        if (seriesStyle.isEmpty() || seriesStyle == QStringLiteral("line"))
            chart.seriesStyle = core::ChartDefinition::SeriesStyle::Line;
        else if (seriesStyle == QStringLiteral("line-points"))
            chart.seriesStyle = core::ChartDefinition::SeriesStyle::LinePoints;
        else if (seriesStyle == QStringLiteral("points"))
            chart.seriesStyle = core::ChartDefinition::SeriesStyle::Points;
        else
            return false;
        chart.title = attributes.value(QStringLiteral("title")).toString();
        bool widthOk = false;
        bool heightOk = false;
        chart.width = attributes.value(QStringLiteral("width")).toDouble(&widthOk);
        chart.height = attributes.value(QStringLiteral("height")).toDouble(&heightOk);
        if (!widthOk || !heightOk)
            return false;
        while (reader.readNext() != QXmlStreamReader::Invalid) {
            if (reader.isEndElement() && reader.name() == QStringLiteral("chart"))
                return true;
            if (!reader.isStartElement())
                continue;
            if (reader.name() == QStringLiteral("var")) {
                if (!chart.variableNameKey.isEmpty())
                    return false;
                chart.variableNameKey = reader.attributes().value(QStringLiteral("key")).toString();
                reader.skipCurrentElement();
            } else if (reader.name() == QStringLiteral("time-range")) {
                chart.timeRange = core::ChartDefinition::AxisRange {};
                if (!parseNativeChartRange(reader, *chart.timeRange))
                    return false;
            } else if (reader.name() == QStringLiteral("value-range")) {
                chart.valueRange = core::ChartDefinition::AxisRange {};
                if (!parseNativeChartRange(reader, *chart.valueRange))
                    return false;
            } else {
                return false;
            }
        }
        return false;
    }
    if (record.data.kind == core::ElementKind::SliderGroup) {
        auto &group = record.data.sliderGroupData;
        bool widthOk = false;
        bool heightOk = false;
        group.width = attributes.value(QStringLiteral("width")).toDouble(&widthOk);
        group.height = attributes.value(QStringLiteral("height")).toDouble(&heightOk);
        if (!widthOk || !heightOk)
            return false;
        while (reader.readNext() != QXmlStreamReader::Invalid) {
            if (reader.isEndElement() && reader.name() == QStringLiteral("sliderGroup"))
                return true;
            if (!reader.isStartElement())
                continue;
            if (reader.name() != QStringLiteral("parameter"))
                return false;
            bool idOk = false;
            const core::EntityId id = reader.attributes().value(QStringLiteral("ref")).toULongLong(&idOk);
            if (!idOk || id == 0)
                return false;
            group.parameterIds.push_back(id);
            reader.skipCurrentElement();
        }
        return false;
    }
    if (record.data.kind == core::ElementKind::Comment) {
        record.data.content = reader.readElementText(QXmlStreamReader::IncludeChildElements);
        return !reader.hasError();
    }

    while (reader.readNext() != QXmlStreamReader::Invalid) {
        if (reader.isEndElement() && reader.name().toString() == tag)
            return true;
        if (!reader.isStartElement())
            continue;
        const QString child = reader.name().toString();
        if (child == QStringLiteral("eqn"))
            record.data.equation = reader.readElementText();
        else if (child == QStringLiteral("initial"))
            record.data.initialEquation = reader.readElementText();
        else if (child == QStringLiteral("dimensions")) {
            if (!parseNativeVariableDimensions(reader, record.data.dimensions))
                return false;
        } else if (child == QStringLiteral("element")) {
            core::ArrayElementEquation entry;
            if (!parseNativeArrayElement(reader, entry))
                return false;
            record.data.elementEquations.push_back(std::move(entry));
        } else if (child == QStringLiteral("boundary")) {
            if (record.data.boundaryCheck)
                return false;
            const QXmlStreamAttributes boundary = reader.attributes();
            const QString enabled = boundary.value(QStringLiteral("enabled")).toString();
            bool minimumOk = false;
            bool maximumOk = false;
            const auto minimum = parseBoundaryNumber(boundary.value(QStringLiteral("minimum")).toString(), minimumOk);
            const auto maximum = parseBoundaryNumber(boundary.value(QStringLiteral("maximum")).toString(), maximumOk);
            if ((!minimum || !minimumOk) || (!maximum || !maximumOk)
                || (enabled != QStringLiteral("true") && enabled != QStringLiteral("false")
                    && enabled != QStringLiteral("1") && enabled != QStringLiteral("0"))) {
                return false;
            }
            record.data.boundaryCheck = core::BoundaryCheck {enabled == QStringLiteral("true") || enabled == QStringLiteral("1"),
                *minimum, *maximum};
            reader.skipCurrentElement();
        } else if (child == QStringLiteral("lookup")) {
            const auto lookup = parseNativeLookup(reader);
            if (!lookup || record.data.lookup || record.data.lookupAlternatives)
                return false;
            record.data.lookup = *lookup;
        } else if (child == QStringLiteral("alternatives")) {
            const auto alternatives = parseNativeLookupAlternatives(reader);
            if (!alternatives || record.data.kind != core::ElementKind::Lookup
                || record.data.lookup || record.data.lookupAlternatives) {
                return false;
            }
            record.data.lookupAlternatives = *alternatives;
        } else if (child == QStringLiteral("series")) {
            if (record.data.kind != core::ElementKind::Data)
                return false;
            if (!parseNativeDataSeries(reader, record.data, document))
                return false;
        } else if (child == QStringLiteral("units"))
            record.data.unit = reader.readElementText();
        else if (child == QStringLiteral("doc"))
            record.data.comment = reader.readElementText();
        else if (child == QStringLiteral("pt")) {
            if (!record.hasProjection)
                return false;
            bool alongOk = false;
            bool offsetOk = false;
            const double along = reader.attributes().value(QStringLiteral("along")).toDouble(&alongOk);
            const double offset = reader.attributes().value(QStringLiteral("offset")).toDouble(&offsetOk);
            if (!alongOk || !offsetOk)
                return false;
            record.projection.route.controlPoints.push_back({{along, offset}, reader.attributes().value(QStringLiteral("automatic")).toInt() != 0});
        } else {
            reader.skipCurrentElement();
        }
    }
    return false;
}

bool validNativeFlag(const QString &value)
{
    return value.isEmpty() || value == QStringLiteral("0") || value == QStringLiteral("1");
}

bool parseNativeLayers(QXmlStreamReader &reader, core::Document &document)
{
    QVector<core::LayerData> layers;
    QSet<core::LayerId> ids;
    QSet<QString> names;
    while (reader.readNext() != QXmlStreamReader::Invalid) {
        if (reader.isEndElement() && reader.name() == QStringLiteral("layers"))
            break;
        if (!reader.isStartElement() || reader.name() != QStringLiteral("layer"))
            continue;
        const QXmlStreamAttributes attributes = reader.attributes();
        bool idOk = false;
        core::LayerData layer;
        layer.id = attributes.value(QStringLiteral("uid")).toULongLong(&idOk);
        layer.name = attributes.value(QStringLiteral("name")).toString().trimmed();
        const QString folded = layer.name.toCaseFolded();
        if (!idOk || layer.id == 0 || layer.name.isEmpty() || ids.contains(layer.id) || names.contains(folded))
            return false;
        const QString visible = attributes.value(QStringLiteral("visible")).toString();
        const QString selectable = attributes.value(QStringLiteral("selectable")).toString();
        const QString locked = attributes.value(QStringLiteral("locked")).toString();
        if (!validNativeFlag(visible) || !validNativeFlag(selectable) || !validNativeFlag(locked))
            return false;
        layer.visible = visible != QStringLiteral("0");
        layer.selectable = selectable != QStringLiteral("0");
        layer.locked = locked == QStringLiteral("1");
        ids.insert(layer.id);
        names.insert(folded);
        layers.push_back(layer);
        reader.skipCurrentElement();
    }
    if (layers.isEmpty() || !ids.contains(core::kDefaultLayerId))
        return false;
    for (int index = 0; index < layers.size(); ++index) {
        if (!document.restoreLayer(core::kDefaultViewId, layers[index], index))
            return false;
    }
    return true;
}

bool parseNativeSimulation(QXmlStreamReader &reader, core::Document &document, QString *errorMessage)
{
    const QXmlStreamAttributes attributes = reader.attributes();
    const core::SimulationSettings &current = document.simulationSettings();
    double start = current.initialTime();
    double stop = current.finalTime();
    double timeStep = current.timeStep();
    double savePeriod = current.savePeriod();
    bool startOk = true;
    bool stopOk = true;
    bool dtOk = true;
    bool saveIntervalOk = true;
    if (attributes.hasAttribute(QStringLiteral("start")))
        start = attributes.value(QStringLiteral("start")).toDouble(&startOk);
    if (attributes.hasAttribute(QStringLiteral("stop")))
        stop = attributes.value(QStringLiteral("stop")).toDouble(&stopOk);
    if (attributes.hasAttribute(QStringLiteral("dt")))
        timeStep = attributes.value(QStringLiteral("dt")).toDouble(&dtOk);
    if (attributes.hasAttribute(QStringLiteral("save-interval")))
        savePeriod = attributes.value(QStringLiteral("save-interval")).toDouble(&saveIntervalOk);
    const QString method = attributes.value(QStringLiteral("method")).toString().trimmed();
    core::IntegrationMethod integrationMethod = current.integrationMethod();
    if (method.compare(QStringLiteral("euler"), Qt::CaseInsensitive) == 0) {
        integrationMethod = core::IntegrationMethod::Euler;
    } else if (method.compare(QStringLiteral("rk4"), Qt::CaseInsensitive) == 0) {
        integrationMethod = core::IntegrationMethod::RungeKutta4;
    } else if (!method.isEmpty()) {
        setError(errorMessage, translate("The QDS integration method is invalid."));
        return false;
    }
    const QString timeUnit = attributes.hasAttribute(QStringLiteral("time-unit"))
        ? attributes.value(QStringLiteral("time-unit")).toString() : current.timeUnit();
    const QString savePerText = attributes.value(QStringLiteral("save-per-time-step")).toString().trimmed();
    bool savePerTimeStep = false;
    bool savePerTimeStepOk = true;
    if (savePerText.compare(QStringLiteral("true"), Qt::CaseInsensitive) == 0 || savePerText == QStringLiteral("1")) {
        savePerTimeStep = true;
    } else if (!savePerText.isEmpty() && savePerText.compare(QStringLiteral("false"), Qt::CaseInsensitive) != 0
        && savePerText != QStringLiteral("0")) {
        savePerTimeStepOk = false;
    }
    if (!startOk || !stopOk || !dtOk || !saveIntervalOk || !savePerTimeStepOk
        || !document.setSimulationSettings({start, stop, timeStep, savePeriod, integrationMethod, timeUnit, savePerTimeStep})) {
        setError(errorMessage, translate("The QDS simulation settings are invalid."));
        return false;
    }
    reader.skipCurrentElement();
    return true;
}

bool parseNativeMonteCarlo(QXmlStreamReader &reader, core::MonteCarloSettings &settings, QString *errorMessage)
{
    const QXmlStreamAttributes attributes = reader.attributes();
    bool sampleCountOk = true;
    if (attributes.hasAttribute(QStringLiteral("sample-count")))
        settings.sampleCount = attributes.value(QStringLiteral("sample-count")).toInt(&sampleCountOk);
    if (!sampleCountOk || settings.sampleCount <= 0) {
        setError(errorMessage, translate("The QDS Monte Carlo settings are invalid."));
        return false;
    }
    while (!reader.atEnd()) {
        reader.readNext();
        if (reader.isEndElement())
            break;
        if (!reader.isStartElement())
            continue;
        if (reader.name() == QStringLiteral("lookup-parameter")) {
            const QXmlStreamAttributes attributes = reader.attributes();
            const QString name = attributes.value(QStringLiteral("name")).toString();
            const QString kind = attributes.value(QStringLiteral("kind")).toString();
            core::LookupChoiceDistributionSpec spec;
            bool valid = !name.isEmpty() && !settings.lookupParameters.contains(name)
                && !settings.parameters.contains(name);
            if (kind == QStringLiteral("fixed")) {
                spec.source = core::FixedLookupChoice {attributes.value(QStringLiteral("choice")).toString()};
                reader.skipCurrentElement();
            } else if (kind == QStringLiteral("weighted")) {
                core::WeightedLookupChoices choices;
                while (reader.readNext() != QXmlStreamReader::Invalid) {
                    if (reader.isEndElement() && reader.name() == QStringLiteral("lookup-parameter"))
                        break;
                    if (!reader.isStartElement() || reader.name() != QStringLiteral("choice"))
                        continue;
                    bool ok = false;
                    const double weight = reader.attributes().value(QStringLiteral("weight")).toDouble(&ok);
                    choices.push_back({reader.attributes().value(QStringLiteral("key")).toString(), weight});
                    valid = valid && ok;
                    reader.skipCurrentElement();
                }
                spec.source = std::move(choices);
            } else {
                valid = false;
                reader.skipCurrentElement();
            }
            if (!valid) {
                setError(errorMessage, translate("The QDS Monte Carlo settings are invalid."));
                return false;
            }
            settings.lookupParameters.insert(name, std::move(spec));
            continue;
        }
        if (reader.name() != QStringLiteral("parameter")) {
            reader.skipCurrentElement();
            continue;
        }
        const QXmlStreamAttributes parameter = reader.attributes();
        core::DistributionSpec spec;
        const QString kind = parameter.value(QStringLiteral("kind")).toString();
        bool foundKind = false;
        for (int raw = 0; raw <= static_cast<int>(core::DistributionKind::PiecewisePdf); ++raw) {
            const auto candidate = static_cast<core::DistributionKind>(raw);
            if (distributionKindName(candidate) == kind) {
                spec.kind = candidate;
                foundKind = true;
                break;
            }
        }
        if (!foundKind && kind == QStringLiteral("lookup")) {
            spec.kind = core::DistributionKind::PiecewisePdf;
            foundKind = true;
        }
        const QString name = parameter.value(QStringLiteral("name")).toString();
        const QStringList values = parameter.value(QStringLiteral("values")).toString().split(',', Qt::SkipEmptyParts);
        bool valid = foundKind && !name.isEmpty() && !values.isEmpty();
        for (const QString &value : values) {
            bool ok = false;
            spec.parameters.push_back(value.toDouble(&ok));
            valid = valid && ok;
        }
        if (parameter.hasAttribute(QStringLiteral("truncate-min"))) {
            bool ok = false;
            spec.truncateMinimum = parameter.value(QStringLiteral("truncate-min")).toDouble(&ok);
            valid = valid && ok;
        }
        if (parameter.hasAttribute(QStringLiteral("truncate-max"))) {
            bool ok = false;
            spec.truncateMaximum = parameter.value(QStringLiteral("truncate-max")).toDouble(&ok);
            valid = valid && ok;
        }
        const bool hasInlineTable = parameter.hasAttribute(QStringLiteral("table-x"))
            || parameter.hasAttribute(QStringLiteral("table-y"));
        if (hasInlineTable) {
            core::DistributionTable table;
            const QStringList x = parameter.value(QStringLiteral("table-x")).toString().split(',', Qt::SkipEmptyParts);
            const QStringList y = parameter.value(QStringLiteral("table-y")).toString().split(',', Qt::SkipEmptyParts);
            valid = valid && !x.isEmpty() && x.size() == y.size();
            for (int index = 0; index < x.size() && index < y.size(); ++index) {
                bool xOk = false;
                bool yOk = false;
                table.x.push_back(x[index].toDouble(&xOk));
                table.y.push_back(y[index].toDouble(&yOk));
                valid = valid && xOk && yOk;
            }
            spec.table = std::move(table);
        }
        if (parameter.hasAttribute(QStringLiteral("lookup"))) {
            valid = valid && !hasInlineTable;
            spec.table = core::DistributionLookupReference {parameter.value(QStringLiteral("lookup")).toString()};
        }
        if (!valid || settings.parameters.contains(name) || settings.lookupParameters.contains(name)) {
            setError(errorMessage, translate("The QDS Monte Carlo settings are invalid."));
            return false;
        }
        settings.parameters.insert(name, spec);
        reader.skipCurrentElement();
    }
    return !reader.hasError();
}

bool validViewWorkspace(const ViewWorkspace &workspace)
{
    return workspace.viewId != 0 && std::isfinite(workspace.zoom) && workspace.zoom > 0.0
        && std::isfinite(workspace.center.x) && std::isfinite(workspace.center.y);
}

bool validWorkspace(const core::Document &document, const Workspace &workspace)
{
    bool activeFound = false;
    for (const core::ViewDefinition *view : document.views())
        activeFound = activeFound || view->id() == workspace.activeViewId;
    if (!activeFound)
        return false;
    if ((workspace.customRunDirectory && workspace.runDirectory.trimmed().isEmpty())
        || (!workspace.customRunDirectory && !workspace.runDirectory.isEmpty()))
        return false;
    QSet<core::ViewId> ids;
    for (const ViewWorkspace &view : workspace.views) {
        bool found = false;
        for (const core::ViewDefinition *candidate : document.views())
            found = found || candidate->id() == view.viewId;
        if (!found || ids.contains(view.viewId) || !validViewWorkspace(view))
            return false;
        ids.insert(view.viewId);
    }
    return true;
}

bool parseLegacyNativeXml(const QByteArray &xml, core::Document &document, Workspace &workspace, QString *errorMessage)
{
    QXmlStreamReader reader(xml);
    core::Document parsed;
    ViewWorkspace parsedWorkspace;
    parsedWorkspace.viewId = core::kDefaultViewId;
    QVector<NativeRecord> records;
    std::unordered_set<quint64> uniqueUids;
    bool foundRoot = false;
    bool layersSeen = false;
    while (!reader.atEnd()) {
        reader.readNext();
        if (!reader.isStartElement())
            continue;
        if (reader.name() == QStringLiteral("qds-document")) {
            foundRoot = reader.attributes().value(QStringLiteral("version")).toString() == QStringLiteral("1");
            continue;
        }
        if (reader.name() == QStringLiteral("model") || reader.name() == QStringLiteral("diagram"))
            continue;
        if (reader.name() == QStringLiteral("layers")) {
            if (layersSeen || !parseNativeLayers(reader, parsed)) {
                setError(errorMessage, translate("The QDS layers are invalid."));
                return false;
            }
            layersSeen = true;
            continue;
        }
        if (reader.name() == QStringLiteral("macros")) {
            if (!parseNativeMacros(reader, parsed)) {
                setError(errorMessage, translate("The QDS macros are invalid."));
                return false;
            }
            continue;
        }
        if (reader.name() == QStringLiteral("dimensions")) {
            if (!parseNativeDimensions(reader, parsed)) {
                setError(errorMessage, translate("The QDS dimensions are invalid."));
                return false;
            }
            continue;
        }
        if (reader.name() == QStringLiteral("simulation")) {
            if (!parseNativeSimulation(reader, parsed, errorMessage))
                return false;
            continue;
        }
        if (reader.name() == QStringLiteral("workspace")) {
            const QXmlStreamAttributes attributes = reader.attributes();
            bool zoomOk = true;
            bool xOk = true;
            bool yOk = true;
            bool scrollXOk = true;
            bool scrollYOk = true;
            if (attributes.hasAttribute(QStringLiteral("zoom"))) {
                parsedWorkspace.hasViewport = true;
                parsedWorkspace.zoom = attributes.value(QStringLiteral("zoom")).toDouble(&zoomOk);
            }
            if (attributes.hasAttribute(QStringLiteral("center-x"))) {
                parsedWorkspace.hasViewport = true;
                parsedWorkspace.center.x = attributes.value(QStringLiteral("center-x")).toDouble(&xOk);
            }
            if (attributes.hasAttribute(QStringLiteral("center-y"))) {
                parsedWorkspace.hasViewport = true;
                parsedWorkspace.center.y = attributes.value(QStringLiteral("center-y")).toDouble(&yOk);
            }
            if (attributes.hasAttribute(QStringLiteral("scroll-x"))) {
                parsedWorkspace.hasScrollValues = true;
                parsedWorkspace.scrollX = attributes.value(QStringLiteral("scroll-x")).toInt(&scrollXOk);
            }
            if (attributes.hasAttribute(QStringLiteral("scroll-y"))) {
                parsedWorkspace.hasScrollValues = true;
                parsedWorkspace.scrollY = attributes.value(QStringLiteral("scroll-y")).toInt(&scrollYOk);
            }
            if (!zoomOk || !xOk || !yOk || !scrollXOk || !scrollYOk || !validViewWorkspace(parsedWorkspace)) {
                setError(errorMessage, translate("The QDS workspace is invalid."));
                return false;
            }
            reader.skipCurrentElement();
            continue;
        }
        bool validKind = false;
        nativeKind(reader.name().toString(), validKind);
        if (!validKind) {
            reader.skipCurrentElement();
            continue;
        }
        NativeRecord record;
        if (!parseNativeElement(reader, record, parsed) || !uniqueUids.insert(record.uid).second) {
            setError(errorMessage, translate("The QDS document contains an invalid or duplicate element."));
            return false;
        }
        records.push_back(std::move(record));
    }
    if (reader.hasError() || !foundRoot) {
        setError(errorMessage, translate("The document is not a supported QDS file."));
        return false;
    }

    if (!layersSeen) {
        QSet<quint8> levels;
        for (const NativeRecord &record : records) {
            if (record.legacyHideLevel > 0)
                levels.insert(record.legacyHideLevel);
        }
        QList<quint8> orderedLevels(levels.begin(), levels.end());
        std::sort(orderedLevels.begin(), orderedLevels.end());
        QHash<quint8, core::LayerId> layerIds;
        for (quint8 level : orderedLevels) {
            const core::LayerId id = parsed.createLayer(core::kDefaultViewId, QStringLiteral("Level %1").arg(level));
            if (id == 0 || !parsed.setLayerState(core::kDefaultViewId, id, false, true, false)
                || (parsed.view(core::kDefaultViewId).layers().size() > 2
                    && !parsed.moveLayer(core::kDefaultViewId, id, parsed.view(core::kDefaultViewId).layers().size() - 2))) {
                setError(errorMessage, translate("Could not upgrade the QDS hidden levels."));
                return false;
            }
            layerIds.insert(level, id);
        }
        for (NativeRecord &record : records) {
            if (record.hasProjection)
                record.projection.layerId = layerIds.value(record.legacyHideLevel, core::kDefaultLayerId);
        }
    }

    QHash<int, QVector<int>> loopSerials;
    for (const NativeRecord &record : records) {
        if (record.data.kind == core::ElementKind::LoopIdentifier)
            loopSerials[static_cast<int>(record.data.loopKind)].push_back(record.data.loopSerial);
    }
    for (QVector<int> &serials : loopSerials) {
        std::sort(serials.begin(), serials.end());
        for (int index = 0; index < serials.size(); ++index) {
            if (serials[index] != index + 1) {
                setError(errorMessage, translate("The QDS loop identifier sequence is invalid."));
                return false;
            }
        }
    }

    UidMap uids;
    core::EntityId nextId = 1;
    for (const NativeRecord &record : records) {
        if (record.data.kind == core::ElementKind::Flow || record.data.kind == core::ElementKind::Connector)
            continue;
        if (!parsed.restore(record.data)) {
            setError(errorMessage, translate("Could not restore a QDS model element."));
            return false;
        }
        if (record.hasProjection
            && !parsed.applyProjection({core::kDefaultViewId, nextId, record.projection})) {
            setError(errorMessage, translate("Could not restore a QDS projection."));
            return false;
        }
        uids[record.uid] = nextId++;
    }
    for (const NativeRecord &record : records) {
        if (record.data.kind != core::ElementKind::Flow && record.data.kind != core::ElementKind::Connector)
            continue;
        NativeRecord mapped = record;
        mapped.data.flowEndpoints = {mappedId(uids, mapped.data.flowEndpoints.from), mappedId(uids, mapped.data.flowEndpoints.to)};
        mapped.data.from = mappedId(uids, mapped.data.from);
        mapped.data.to = mappedId(uids, mapped.data.to);
        if ((record.data.kind == core::ElementKind::Flow
                && (mapped.data.flowEndpoints.from == 0 || mapped.data.flowEndpoints.to == 0))
            || (record.data.kind == core::ElementKind::Connector && (mapped.data.from == 0 || mapped.data.to == 0))) {
            setError(errorMessage, translate("The QDS document contains an invalid endpoint reference."));
            return false;
        }
        if (record.data.kind == core::ElementKind::Connector
            && (!dynamic_cast<const core::ModelElement *>(parsed.find(mapped.data.from))
                || !dynamic_cast<const core::ModelElement *>(parsed.find(mapped.data.to))))
            continue;
        if (!parsed.restore(mapped.data)) {
            setError(errorMessage, translate("Could not restore a routed QDS element."));
            return false;
        }
        if (record.hasProjection
            && !parsed.applyProjection({core::kDefaultViewId, nextId, record.projection})) {
            setError(errorMessage, translate("Could not restore a QDS projection."));
            return false;
        }
        uids[record.uid] = nextId++;
    }
    parsed.rebuildFormulas();
    workspace = {};
    if (parsedWorkspace.hasViewport || parsedWorkspace.hasScrollValues)
        workspace.views.push_back(parsedWorkspace);
    document = std::move(parsed);
    return true;
}

struct NativeProjectionRecord {
    quint64 uid = 0;
    core::ViewProjection projection;
};

struct NativeViewRecord {
    quint64 uid = 0;
    QString name;
    quint64 defaultLayerUid = 0;
    QVector<core::LayerData> layers;
    QVector<NativeProjectionRecord> projections;
    QVector<NativeRecord> ownedElements;
};

bool parseNativeProjection(QXmlStreamReader &reader, NativeProjectionRecord &record)
{
    const QXmlStreamAttributes attributes = reader.attributes();
    bool uidOk = false;
    bool layerOk = false;
    bool xOk = false;
    bool yOk = false;
    record.uid = attributes.value(QStringLiteral("ref")).toULongLong(&uidOk);
    record.projection.layerId = attributes.value(QStringLiteral("layer-id")).toULongLong(&layerOk);
    record.projection.position = {attributes.value(QStringLiteral("x")).toDouble(&xOk),
        attributes.value(QStringLiteral("y")).toDouble(&yOk)};
    if (!uidOk || record.uid == 0 || !layerOk || record.projection.layerId == 0 || !xOk || !yOk
        || !std::isfinite(record.projection.position.x) || !std::isfinite(record.projection.position.y))
        return false;
    record.projection.font.family = attributes.value(QStringLiteral("font-family")).toString();
    if (attributes.hasAttribute(QStringLiteral("font-size"))) {
        bool sizeOk = false;
        record.projection.font.pointSize = attributes.value(QStringLiteral("font-size")).toInt(&sizeOk);
        if (!sizeOk || record.projection.font.pointSize <= 0)
            return false;
    }
    const QString manual = attributes.value(QStringLiteral("manual")).toString();
    const QString locked = attributes.value(QStringLiteral("locked")).toString();
    if (!validNativeFlag(manual) || !validNativeFlag(locked))
        return false;
    record.projection.route.manual = manual == QStringLiteral("1");
    record.projection.route.locked = locked == QStringLiteral("1");
    const QString mode = attributes.value(QStringLiteral("mode")).toString();
    if (mode == QStringLiteral("straight"))
        record.projection.route.mode = core::RouteMode::Straight;
    else if (mode == QStringLiteral("bezier"))
        record.projection.route.mode = core::RouteMode::Bezier;
    else if (mode == QStringLiteral("orthogonal"))
        record.projection.route.mode = core::RouteMode::Orthogonal;
    else if (!mode.isEmpty())
        return false;
    while (reader.readNext() != QXmlStreamReader::Invalid) {
        if (reader.isEndElement() && reader.name() == QStringLiteral("projection"))
            return record.projection.route.mode != core::RouteMode::Bezier
                || record.projection.route.controlPoints.size() <= 1;
        if (!reader.isStartElement())
            continue;
        if (reader.name() != QStringLiteral("pt"))
            return false;
        bool alongOk = false;
        bool offsetOk = false;
        const double along = reader.attributes().value(QStringLiteral("along")).toDouble(&alongOk);
        const double offset = reader.attributes().value(QStringLiteral("offset")).toDouble(&offsetOk);
        const QString automatic = reader.attributes().value(QStringLiteral("automatic")).toString();
        if (!alongOk || !offsetOk || !std::isfinite(along) || !std::isfinite(offset) || !validNativeFlag(automatic))
            return false;
        record.projection.route.controlPoints.push_back({{along, offset}, automatic == QStringLiteral("1")});
        reader.skipCurrentElement();
    }
    return false;
}

bool parseNativeLayerDefinitions(QXmlStreamReader &reader, QVector<core::LayerData> &layers)
{
    QSet<core::LayerId> ids;
    QSet<QString> names;
    while (reader.readNext() != QXmlStreamReader::Invalid) {
        if (reader.isEndElement() && reader.name() == QStringLiteral("layers"))
            return !layers.isEmpty();
        if (!reader.isStartElement())
            continue;
        if (reader.name() != QStringLiteral("layer"))
            return false;
        const QXmlStreamAttributes attributes = reader.attributes();
        bool idOk = false;
        core::LayerData layer;
        layer.id = attributes.value(QStringLiteral("uid")).toULongLong(&idOk);
        layer.name = attributes.value(QStringLiteral("name")).toString().trimmed();
        const QString folded = layer.name.toCaseFolded();
        if (!idOk || layer.id == 0 || layer.name.isEmpty() || ids.contains(layer.id) || names.contains(folded))
            return false;
        const QString visible = attributes.value(QStringLiteral("visible")).toString();
        const QString selectable = attributes.value(QStringLiteral("selectable")).toString();
        const QString locked = attributes.value(QStringLiteral("locked")).toString();
        if (!validNativeFlag(visible) || !validNativeFlag(selectable) || !validNativeFlag(locked))
            return false;
        layer.visible = visible != QStringLiteral("0");
        layer.selectable = selectable != QStringLiteral("0");
        layer.locked = locked == QStringLiteral("1");
        ids.insert(layer.id);
        names.insert(folded);
        layers.push_back(layer);
        reader.skipCurrentElement();
    }
    return false;
}

bool parseNativeView(QXmlStreamReader &reader, NativeViewRecord &view, const core::Document &document,
    std::unordered_set<quint64> &uniqueUids)
{
    const QXmlStreamAttributes attributes = reader.attributes();
    bool uidOk = false;
    bool defaultOk = false;
    view.uid = attributes.value(QStringLiteral("uid")).toULongLong(&uidOk);
    view.name = attributes.value(QStringLiteral("name")).toString().trimmed();
    view.defaultLayerUid = attributes.value(QStringLiteral("default-layer")).toULongLong(&defaultOk);
    if (!uidOk || view.uid == 0 || view.name.isEmpty() || !defaultOk || view.defaultLayerUid == 0)
        return false;
    bool layersSeen = false;
    QSet<quint64> projectionIds;
    while (reader.readNext() != QXmlStreamReader::Invalid) {
        if (reader.isEndElement() && reader.name() == QStringLiteral("view")) {
            if (!layersSeen)
                return false;
            bool defaultFound = false;
            for (const core::LayerData &layer : view.layers)
                defaultFound = defaultFound || layer.id == view.defaultLayerUid;
            return defaultFound;
        }
        if (!reader.isStartElement())
            continue;
        if (reader.name() == QStringLiteral("layers")) {
            if (layersSeen || !view.projections.isEmpty() || !view.ownedElements.isEmpty()
                || !parseNativeLayerDefinitions(reader, view.layers))
                return false;
            layersSeen = true;
        } else if (reader.name() == QStringLiteral("projection")) {
            NativeProjectionRecord projection;
            if (!parseNativeProjection(reader, projection) || projectionIds.contains(projection.uid))
                return false;
            projectionIds.insert(projection.uid);
            view.projections.push_back(std::move(projection));
        } else if (reader.name() == QStringLiteral("comment") || reader.name() == QStringLiteral("loop")
            || reader.name() == QStringLiteral("chart") || reader.name() == QStringLiteral("sliderGroup")) {
            NativeRecord record;
            if (!parseNativeElement(reader, record, document) || !uniqueUids.insert(record.uid).second
                || projectionIds.contains(record.uid))
                return false;
            projectionIds.insert(record.uid);
            view.ownedElements.push_back(std::move(record));
        } else {
            return false;
        }
    }
    return false;
}

bool parseNativeViews(QXmlStreamReader &reader, QVector<NativeViewRecord> &views, const core::Document &document,
    std::unordered_set<quint64> &uniqueUids)
{
    QSet<quint64> ids;
    QSet<QString> names;
    QSet<core::LayerId> layerIds;
    while (reader.readNext() != QXmlStreamReader::Invalid) {
        if (reader.isEndElement() && reader.name() == QStringLiteral("views"))
            return !views.isEmpty() && ids.contains(core::kDefaultViewId);
        if (!reader.isStartElement())
            continue;
        if (reader.name() != QStringLiteral("view"))
            return false;
        NativeViewRecord view;
        if (!parseNativeView(reader, view, document, uniqueUids) || ids.contains(view.uid)
            || names.contains(view.name.toCaseFolded()))
            return false;
        for (const core::LayerData &layer : view.layers) {
            if (layerIds.contains(layer.id))
                return false;
            layerIds.insert(layer.id);
        }
        ids.insert(view.uid);
        names.insert(view.name.toCaseFolded());
        views.push_back(std::move(view));
    }
    return false;
}

bool parseNativeWorkspaceV2(QXmlStreamReader &reader, Workspace &workspace)
{
    bool activeOk = false;
    workspace.activeViewId = reader.attributes().value(QStringLiteral("active-view")).toULongLong(&activeOk);
    if (!activeOk || workspace.activeViewId == 0)
        return false;
    const QString runMode = reader.attributes().value(QStringLiteral("run-directory-mode")).toString();
    if (!runMode.isEmpty() && runMode != QStringLiteral("default") && runMode != QStringLiteral("custom"))
        return false;
    workspace.customRunDirectory = runMode == QStringLiteral("custom");
    workspace.runDirectory = reader.attributes().value(QStringLiteral("run-directory")).toString();
    if ((workspace.customRunDirectory && workspace.runDirectory.trimmed().isEmpty())
        || (!workspace.customRunDirectory && !workspace.runDirectory.isEmpty()))
        return false;
    QSet<core::ViewId> ids;
    while (reader.readNext() != QXmlStreamReader::Invalid) {
        if (reader.isEndElement() && reader.name() == QStringLiteral("workspace"))
            return true;
        if (!reader.isStartElement())
            continue;
        if (reader.name() != QStringLiteral("view"))
            return false;
        const QXmlStreamAttributes attributes = reader.attributes();
        ViewWorkspace view;
        bool idOk = false;
        bool zoomOk = true;
        bool xOk = true;
        bool yOk = true;
        bool scrollXOk = true;
        bool scrollYOk = true;
        view.viewId = attributes.value(QStringLiteral("ref")).toULongLong(&idOk);
        if (attributes.hasAttribute(QStringLiteral("zoom"))) {
            view.hasViewport = true;
            view.zoom = attributes.value(QStringLiteral("zoom")).toDouble(&zoomOk);
        }
        if (attributes.hasAttribute(QStringLiteral("center-x"))) {
            view.hasViewport = true;
            view.center.x = attributes.value(QStringLiteral("center-x")).toDouble(&xOk);
        }
        if (attributes.hasAttribute(QStringLiteral("center-y"))) {
            view.hasViewport = true;
            view.center.y = attributes.value(QStringLiteral("center-y")).toDouble(&yOk);
        }
        if (attributes.hasAttribute(QStringLiteral("scroll-x"))) {
            view.hasScrollValues = true;
            view.scrollX = attributes.value(QStringLiteral("scroll-x")).toInt(&scrollXOk);
        }
        if (attributes.hasAttribute(QStringLiteral("scroll-y"))) {
            view.hasScrollValues = true;
            view.scrollY = attributes.value(QStringLiteral("scroll-y")).toInt(&scrollYOk);
        }
        if (!idOk || ids.contains(view.viewId) || !zoomOk || !xOk || !yOk || !scrollXOk || !scrollYOk
            || !validViewWorkspace(view))
            return false;
        ids.insert(view.viewId);
        workspace.views.push_back(view);
        reader.skipCurrentElement();
    }
    return false;
}

bool applyNativeProjection(core::Document &document, core::ViewId viewId, core::EntityId id,
    const core::ViewProjection &projection)
{
    if (!document.applyProjection({viewId, id, projection})
        || !document.setFontStyle(viewId, id, projection.font))
        return false;
    const core::DocumentElement *element = document.find(id);
    if (element && (element->kind() == core::ElementKind::Flow || element->kind() == core::ElementKind::Connector))
        return document.setRoute(viewId, id, projection.route);
    return true;
}

bool restoreNativeViews(core::Document &document, const QVector<NativeViewRecord> &records,
    UidMap &uids, core::EntityId &nextId, Workspace &workspace, QString *errorMessage)
{
    QHash<quint64, core::ViewId> viewIds;
    QHash<quint64, QHash<quint64, core::LayerId>> layerIds;
    for (const NativeViewRecord &record : records) {
        core::ViewId viewId = core::kDefaultViewId;
        if (record.uid == core::kDefaultViewId) {
            if (!document.renameView(viewId, record.name))
                return false;
        } else {
            viewId = document.createView(record.name);
            if (viewId == 0)
                return false;
        }
        viewIds.insert(record.uid, viewId);
        QHash<quint64, core::LayerId> mapping;
        QVector<core::LayerData> mappedLayers;
        for (const core::LayerData &layer : record.layers) {
            core::LayerData mapped = layer;
            if (layer.id == record.defaultLayerUid) {
                mapped.id = document.view(viewId).defaultLayerId();
            } else {
                mapped.id = document.createLayer(viewId, layer.name);
                if (mapped.id == 0)
                    return false;
            }
            mapping.insert(layer.id, mapped.id);
            mappedLayers.push_back(mapped);
        }
        core::ViewSnapshot snapshot = document.captureView(viewId);
        snapshot.layers = mappedLayers;
        if (!document.applyView(snapshot, -1))
            return false;
        layerIds.insert(record.uid, mapping);
    }
    for (int index = 0; index < records.size(); ++index) {
        const core::ViewId id = viewIds.value(records[index].uid);
        int current = 0;
        const QVector<const core::ViewDefinition *> ordered = document.views();
        while (current < ordered.size() && ordered[current]->id() != id)
            ++current;
        if (current != index && !document.moveView(id, index))
            return false;
    }

    QSet<quint64> privateUids;
    for (const NativeViewRecord &view : records) {
        const core::ViewId viewId = viewIds.value(view.uid);
        const QHash<quint64, core::LayerId> layers = layerIds.value(view.uid);
        for (const NativeRecord &owned : view.ownedElements) {
            NativeRecord mapped = owned;
            mapped.data.id = nextId++;
            if (mapped.data.kind == core::ElementKind::SliderGroup) {
                for (core::EntityId &parameterId : mapped.data.sliderGroupData.parameterIds) {
                    parameterId = mappedId(uids, parameterId);
                    if (parameterId == 0) {
                        setError(errorMessage, translate("The QDS document contains an invalid parameter reference."));
                        return false;
                    }
                }
            }
            mapped.projection.layerId = layers.value(owned.projection.layerId);
            if (mapped.projection.layerId == 0 || !document.restore(mapped.data)
                || !applyNativeProjection(document, viewId, mapped.data.id, mapped.projection))
                return false;
            uids[owned.uid] = mapped.data.id;
            privateUids.insert(owned.uid);
        }
    }
    for (const NativeViewRecord &view : records) {
        const core::ViewId viewId = viewIds.value(view.uid);
        const QHash<quint64, core::LayerId> layers = layerIds.value(view.uid);
        for (const NativeProjectionRecord &projection : view.projections) {
            if (privateUids.contains(projection.uid))
                return false;
            const core::EntityId id = mappedId(uids, projection.uid);
            core::ViewProjection mapped = projection.projection;
            mapped.layerId = layers.value(mapped.layerId);
            if (id == 0 || mapped.layerId == 0 || !applyNativeProjection(document, viewId, id, mapped)) {
                setError(errorMessage, translate("The QDS document contains an invalid projection reference."));
                return false;
            }
        }
    }
    for (ViewWorkspace &view : workspace.views) {
        const core::ViewId mapped = viewIds.value(view.viewId);
        if (mapped == 0)
            return false;
        view.viewId = mapped;
    }
    workspace.activeViewId = viewIds.value(workspace.activeViewId);
    return workspace.activeViewId != 0;
}

bool parseNativeXmlV2(const QByteArray &xml, core::Document &document, Workspace &workspace, QString *errorMessage)
{
    QXmlStreamReader reader(xml);
    core::Document parsed;
    Workspace parsedWorkspace;
    QVector<NativeRecord> records;
    QVector<NativeViewRecord> views;
    QVector<core::ConditionalAssertionData> assertions;
    bool assertionsSeen = false;
    core::MonteCarloSettings monteCarloSettings;
    bool monteCarloSeen = false;
    bool interactiveSimulationSeen = false;
    std::unordered_set<quint64> uniqueUids;
    bool foundRoot = false;
    bool modelSeen = false;
    bool viewsSeen = false;
    bool workspaceSeen = false;
    while (!reader.atEnd()) {
        reader.readNext();
        if (!reader.isStartElement())
            continue;
        if (reader.name() == QStringLiteral("qds-document")) {
            foundRoot = reader.attributes().value(QStringLiteral("version")).toString() == QStringLiteral("2");
            continue;
        }
        if (reader.name() == QStringLiteral("model")) {
            if (modelSeen)
                return false;
            modelSeen = true;
            continue;
        }
        if (reader.name() == QStringLiteral("views")) {
            if (viewsSeen || !parseNativeViews(reader, views, parsed, uniqueUids)) {
                setError(errorMessage, translate("The QDS views are invalid."));
                return false;
            }
            viewsSeen = true;
            continue;
        }
        if (reader.name() == QStringLiteral("workspace")) {
            if (workspaceSeen || !parseNativeWorkspaceV2(reader, parsedWorkspace)) {
                setError(errorMessage, translate("The QDS workspace is invalid."));
                return false;
            }
            workspaceSeen = true;
            continue;
        }
        if (reader.name() == QStringLiteral("macros")) {
            if (!parseNativeMacros(reader, parsed))
                return false;
            continue;
        }
        if (reader.name() == QStringLiteral("assertions")) {
            if (assertionsSeen || !parseNativeAssertions(reader, assertions))
                return false;
            assertionsSeen = true;
            continue;
        }
        if (reader.name() == QStringLiteral("dimensions")) {
            if (!parseNativeDimensions(reader, parsed))
                return false;
            continue;
        }
        if (reader.name() == QStringLiteral("simulation")) {
            if (!parseNativeSimulation(reader, parsed, errorMessage))
                return false;
            continue;
        }
        if (reader.name() == QStringLiteral("monte-carlo")) {
            if (monteCarloSeen || !parseNativeMonteCarlo(reader, monteCarloSettings, errorMessage))
                return false;
            monteCarloSeen = true;
            continue;
        }
        if (reader.name() == QStringLiteral("interactive-simulation")) {
            bool intervalOk = false;
            const quint64 interval = reader.attributes().value(QStringLiteral("checkpoint-interval"))
                .toULongLong(&intervalOk);
            if (interactiveSimulationSeen || !intervalOk
                || !parsed.setInteractiveSimulationSettings(core::InteractiveSimulationSettings(interval))) {
                setError(errorMessage, translate("The QDS interactive simulation settings are invalid."));
                return false;
            }
            interactiveSimulationSeen = true;
            reader.skipCurrentElement();
            continue;
        }
        bool validKind = false;
        const core::ElementKind kind = nativeKind(reader.name().toString(), validKind);
        if (!validKind || kind == core::ElementKind::Comment || kind == core::ElementKind::LoopIdentifier
            || kind == core::ElementKind::Chart || kind == core::ElementKind::SliderGroup) {
            reader.skipCurrentElement();
            continue;
        }
        NativeRecord record;
        if (!parseNativeElement(reader, record, parsed, false) || !uniqueUids.insert(record.uid).second) {
            setError(errorMessage, translate("The QDS document contains an invalid or duplicate element."));
            return false;
        }
        records.push_back(std::move(record));
    }
    if (reader.hasError() || !foundRoot || !modelSeen || !viewsSeen || !workspaceSeen) {
        setError(errorMessage, translate("The document is not a supported QDS file."));
        return false;
    }

    UidMap uids;
    core::EntityId nextId = 1;
    for (const NativeRecord &record : records) {
        if (record.data.kind == core::ElementKind::Flow || record.data.kind == core::ElementKind::Connector)
            continue;
        NativeRecord mapped = record;
        mapped.data.id = nextId++;
        if (!parsed.restore(mapped.data))
            return false;
        uids[record.uid] = mapped.data.id;
    }
    for (const NativeRecord &record : records) {
        if (record.data.kind != core::ElementKind::Flow && record.data.kind != core::ElementKind::Connector)
            continue;
        NativeRecord mapped = record;
        mapped.data.id = nextId++;
        mapped.data.flowEndpoints = {mappedId(uids, mapped.data.flowEndpoints.from), mappedId(uids, mapped.data.flowEndpoints.to)};
        mapped.data.from = mappedId(uids, mapped.data.from);
        mapped.data.to = mappedId(uids, mapped.data.to);
        if ((record.data.kind == core::ElementKind::Flow
                && (mapped.data.flowEndpoints.from == 0 || mapped.data.flowEndpoints.to == 0))
            || (record.data.kind == core::ElementKind::Connector && (mapped.data.from == 0 || mapped.data.to == 0))
            || !parsed.restore(mapped.data)) {
            setError(errorMessage, translate("The QDS document contains an invalid endpoint reference."));
            return false;
        }
        uids[record.uid] = mapped.data.id;
    }
    for (core::ConditionalAssertionData &assertion : assertions) {
        if (!parsed.defineAssertion(std::move(assertion))) {
            setError(errorMessage, translate("The QDS assertions are invalid."));
            return false;
        }
    }
    if (monteCarloSeen && !parsed.setMonteCarloSettings(monteCarloSettings)) {
        setError(errorMessage, translate("The QDS Monte Carlo settings are invalid."));
        return false;
    }
    for (const NativeViewRecord &view : views) {
        QHash<int, QVector<int>> serials;
        for (const NativeRecord &owned : view.ownedElements) {
            if (owned.data.kind == core::ElementKind::LoopIdentifier)
                serials[static_cast<int>(owned.data.loopKind)].push_back(owned.data.loopSerial);
        }
        for (QVector<int> &values : serials) {
            std::sort(values.begin(), values.end());
            for (int index = 0; index < values.size(); ++index) {
                if (values[index] != index + 1)
                    return false;
            }
        }
    }
    if (!restoreNativeViews(parsed, views, uids, nextId, parsedWorkspace, errorMessage)) {
        setError(errorMessage, translate("Could not restore the QDS views."));
        return false;
    }
    parsed.rebuildFormulas();
    workspace = parsedWorkspace;
    document = std::move(parsed);
    return true;
}

bool parseNativeXml(const QByteArray &xml, core::Document &document, Workspace &workspace, QString *errorMessage)
{
    QXmlStreamReader reader(xml);
    while (!reader.atEnd() && !reader.isStartElement())
        reader.readNext();
    if (reader.name() != QStringLiteral("qds-document")) {
        setError(errorMessage, translate("The document is not a supported QDS file."));
        return false;
    }
    const QString version = reader.attributes().value(QStringLiteral("version")).toString();
    if (version == QStringLiteral("1"))
        return parseLegacyNativeXml(xml, document, workspace, errorMessage);
    if (version == QStringLiteral("2"))
        return parseNativeXmlV2(xml, document, workspace, errorMessage);
    setError(errorMessage, translate("The document is not a supported QDS file."));
    return false;
}

bool readFileBytes(const QString &fileName, QByteArray &contents, QString *errorMessage)
{
    QFile file(fileName);
    if (!file.open(QIODevice::ReadOnly)) {
        setError(errorMessage, translate("Could not open the file for reading: %1").arg(file.errorString()));
        return false;
    }
    contents = file.readAll();
    if (file.error() != QFileDevice::NoError) {
        setError(errorMessage, translate("Could not read the file: %1").arg(file.errorString()));
        return false;
    }
    return true;
}

bool writeFileBytes(const QString &fileName, const QByteArray &contents, QString *errorMessage)
{
    QSaveFile file(fileName);
    if (!file.open(QIODevice::WriteOnly)) {
        setError(errorMessage, translate("Could not open the file for writing: %1").arg(file.errorString()));
        return false;
    }
    if (file.write(contents) != contents.size() || !file.commit()) {
        setError(errorMessage, translate("Could not write the file: %1").arg(file.errorString()));
        return false;
    }
    return true;
}

} // namespace

QByteArray DocumentFile::toXml(const core::Document &document, const Workspace &workspace, QString *errorMessage)
{
    if (!validWorkspace(document, workspace)) {
        setError(errorMessage, translate("The QDS workspace is invalid."));
        return {};
    }
    return writeNativeXml(document, workspace);
}

bool DocumentFile::fromXml(const QByteArray &xml, core::Document &document, Workspace &workspace, QString *errorMessage)
{
    return parseNativeXml(xml, document, workspace, errorMessage);
}

bool DocumentFile::save(const QString &fileName, const core::Document &document, const Workspace &workspace,
    QString *errorMessage)
{
    const QByteArray xml = toXml(document, workspace, errorMessage);
    if (xml.isEmpty())
        return false;
    const QByteArray archive = makeZip(xml);
    if (archive.isEmpty()) {
        setError(errorMessage, translate("Could not create the QDS ZIP container."));
        return false;
    }
    return writeFileBytes(fileName, archive, errorMessage);
}

bool DocumentFile::open(const QString &fileName, core::Document &document, Workspace &workspace,
    QString *errorMessage, bool *nativeFormat)
{
    if (nativeFormat)
        *nativeFormat = false;
    if (QFileInfo(fileName).suffix().compare(QStringLiteral("mdl"), Qt::CaseInsensitive) == 0) {
        core::Document imported;
        if (!MdlFile::importFile(fileName, imported, errorMessage))
            return false;
        workspace = {};
        document = std::move(imported);
        return true;
    }
    QByteArray contents;
    if (!readFileBytes(fileName, contents, errorMessage))
        return false;
    if (!contents.startsWith("PK")) {
        core::Document imported;
        if (!XmileFile::importFile(fileName, imported, errorMessage))
            return false;
        workspace = {};
        document = std::move(imported);
        return true;
    }

    QByteArray xml;
    if (!readZip(contents, xml, errorMessage) || !fromXml(xml, document, workspace, errorMessage))
        return false;
    if (nativeFormat)
        *nativeFormat = true;
    return true;
}

} // namespace qds::io
