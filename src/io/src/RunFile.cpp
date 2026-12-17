#include <io/RunFile.h>

#include "TextIO.h"
#include "ZipContainer.h"

#include <QCoreApplication>
#include <QCryptographicHash>
#include <QDir>
#include <QDirIterator>
#include <QFile>
#include <QFileInfo>
#include <QSaveFile>
#include <QSet>
#include <QXmlStreamReader>
#include <QXmlStreamWriter>

#include <algorithm>
#include <cmath>
#include <limits>

using namespace qds::core;

namespace qds::io {
namespace {

void setError(QString *errorMessage, const QString &message)
{
    if (errorMessage)
        *errorMessage = message;
}

QString number(double value)
{
    return isMissingValue(value) ? QStringLiteral(":NA:") : QString::number(value, 'g', 17);
}

std::optional<double> parseNumber(const QString &text, bool &valid)
{
    if (text.trimmed().compare(QStringLiteral(":NA:"), Qt::CaseInsensitive) == 0) {
        valid = true;
        return missingValue();
    }
    bool ok = false;
    const double value = text.trimmed().toDouble(&ok);
    valid = ok;
    return ok ? std::optional<double>(value) : std::nullopt;
}

QString kindName(ElementKind kind)
{
    switch (kind) {
    case ElementKind::Stock: return QStringLiteral("stock");
    case ElementKind::Flow: return QStringLiteral("flow");
    case ElementKind::Variable: return QStringLiteral("variable");
    case ElementKind::Data: return QStringLiteral("data");
    case ElementKind::Lookup: return QStringLiteral("lookup");
    default: return {};
    }
}

std::optional<ElementKind> elementKind(const QString &name)
{
    if (name == QStringLiteral("stock")) return ElementKind::Stock;
    if (name == QStringLiteral("flow")) return ElementKind::Flow;
    if (name == QStringLiteral("variable")) return ElementKind::Variable;
    if (name == QStringLiteral("data")) return ElementKind::Data;
    if (name == QStringLiteral("lookup")) return ElementKind::Lookup;
    return std::nullopt;
}

QString inputKindName(ScalarLiteralTargetKind kind)
{
    if (kind == ScalarLiteralTargetKind::LiteralVariable) return QStringLiteral("variable");
    if (kind == ScalarLiteralTargetKind::StockInitialValue) return QStringLiteral("stock-initial");
    return QStringLiteral("flow");
}

std::optional<ScalarLiteralTargetKind> inputKind(const QString &name)
{
    if (name == QStringLiteral("variable")) return ScalarLiteralTargetKind::LiteralVariable;
    if (name == QStringLiteral("stock-initial")) return ScalarLiteralTargetKind::StockInitialValue;
    if (name == QStringLiteral("flow")) return ScalarLiteralTargetKind::ConstantFlow;
    return std::nullopt;
}

QString statusName(SimulationRunStatus status)
{
    if (status == SimulationRunStatus::Completed) return QStringLiteral("completed");
    if (status == SimulationRunStatus::Cancelled) return QStringLiteral("cancelled");
    return QStringLiteral("failed");
}

std::optional<SimulationRunStatus> runStatus(const QString &name)
{
    if (name == QStringLiteral("completed")) return SimulationRunStatus::Completed;
    if (name == QStringLiteral("cancelled")) return SimulationRunStatus::Cancelled;
    if (name == QStringLiteral("failed")) return SimulationRunStatus::Failed;
    return std::nullopt;
}

QString severityName(IssueSeverity severity)
{
    if (severity == IssueSeverity::Note) return QStringLiteral("note");
    if (severity == IssueSeverity::Warning) return QStringLiteral("warning");
    return QStringLiteral("error");
}

std::optional<IssueSeverity> issueSeverity(const QString &name)
{
    if (name == QStringLiteral("note")) return IssueSeverity::Note;
    if (name == QStringLiteral("warning")) return IssueSeverity::Warning;
    if (name == QStringLiteral("error")) return IssueSeverity::Error;
    return std::nullopt;
}

QString sizeList(const QVector<std::size_t> &values, bool oneBased = false)
{
    QStringList parts;
    for (std::size_t value : values)
        parts.push_back(QString::number(value + (oneBased ? 1 : 0)));
    return parts.join(',');
}

std::optional<QVector<std::size_t>> parseSizeList(const QString &text)
{
    QVector<std::size_t> values;
    if (text.trimmed().isEmpty())
        return values;
    const QStringList parts = text.split(',', Qt::SkipEmptyParts);
    for (const QString &part : parts) {
        bool ok = false;
        const qulonglong value = part.trimmed().toULongLong(&ok);
        if (!ok || value > std::numeric_limits<std::size_t>::max())
            return std::nullopt;
        values.push_back(static_cast<std::size_t>(value));
    }
    return values;
}

QByteArray csvField(const QString &value)
{
    QByteArray result;
    if (value.contains(QChar(',')) || value.contains(QChar('"')) || value.contains(QChar('\n'))
        || value.contains(QChar('\r'))) {
        result.append('"');
        QString escaped = value;
        escaped.replace(QStringLiteral("\""), QStringLiteral("\"\""));
        result.append(escaped.toUtf8());
        result.append('"');
        return result;
    }
    return value.toUtf8();
}

QByteArray writeCsv(const QStringList &headers, const QVector<QStringList> &rows)
{
    QByteArray output;
    for (int index = 0; index < headers.size(); ++index) {
        if (index > 0)
            output.append(',');
        output.append(csvField(headers[index]));
    }
    output.append("\r\n");
    for (const QStringList &row : rows) {
        for (int index = 0; index < row.size(); ++index) {
            if (index > 0)
                output.append(',');
            output.append(csvField(row[index]));
        }
        output.append("\r\n");
    }
    return output;
}

std::optional<QVector<QStringList>> parseCsv(const QString &text)
{
    QVector<QStringList> rows;
    QStringList row;
    QString field;
    bool quoted = false;
    bool afterQuote = false;
    for (int index = 0; index < text.size(); ++index) {
        const QChar character = text[index];
        if (quoted) {
            if (character == QChar('"')) {
                if (index + 1 < text.size() && text[index + 1] == QChar('"')) {
                    field.append(QChar('"'));
                    ++index;
                } else {
                    quoted = false;
                    afterQuote = true;
                }
            } else {
                field.append(character);
            }
            continue;
        }
        if (afterQuote && character != QChar(',') && character != QChar('\n') && character != QChar('\r'))
            return std::nullopt;
        afterQuote = false;
        if (character == QChar('"')) {
            if (!field.isEmpty())
                return std::nullopt;
            quoted = true;
        } else if (character == QChar(',')) {
            row.push_back(field);
            field.clear();
        } else if (character == QChar('\n') || character == QChar('\r')) {
            if (character == QChar('\r') && index + 1 < text.size() && text[index + 1] == QChar('\n'))
                ++index;
            row.push_back(field);
            field.clear();
            rows.push_back(row);
            row.clear();
        } else {
            field.append(character);
        }
    }
    if (quoted)
        return std::nullopt;
    if (!field.isEmpty() || !row.isEmpty()) {
        row.push_back(field);
        rows.push_back(row);
    }
    if (rows.isEmpty())
        return std::nullopt;
    const int columns = rows.front().size();
    for (const QStringList &entry : rows) {
        if (entry.size() != columns)
            return std::nullopt;
    }
    return rows;
}

struct VariableColumns {
    explicit VariableColumns(RunVariableInfo value)
        : info(std::move(value))
    {
    }

    RunVariableInfo info;
    bool array = false;
    QVector<QString> dimensions;
    QVector<std::size_t> shape;
    QStringList headers;
    QVector<QVector<std::size_t>> indices;
};

std::size_t elementCount(const QVector<std::size_t> &shape)
{
    std::size_t count = 1;
    for (std::size_t extent : shape)
        count *= extent;
    return count;
}

QVector<std::size_t> linearIndices(std::size_t linear, const QVector<std::size_t> &shape)
{
    QVector<std::size_t> indices(shape.size(), 0);
    for (int dimension = shape.size() - 1; dimension >= 0; --dimension) {
        const std::size_t extent = shape[dimension];
        if (extent != 0) {
            indices[dimension] = linear % extent;
            linear /= extent;
        }
    }
    return indices;
}

std::size_t linearIndex(const QVector<std::size_t> &indices, const QVector<std::size_t> &shape)
{
    std::size_t result = 0;
    for (int dimension = 0; dimension < shape.size(); ++dimension)
        result = result * shape[dimension] + indices[dimension];
    return result;
}

bool makeColumns(const SimulationRun &run, QVector<VariableColumns> &variables, QString *errorMessage)
{
    for (const RunVariableInfo &info : run.variables()) {
        VariableColumns variable(info);
        variable.info = info;
        variable.array = run.isArraySeries(info.nameKey());
        if (!variable.array) {
            variable.headers.push_back(info.nameKey());
            variable.indices.push_back({});
            if (run.series(info.nameKey()).size() != run.times().size()) {
                setError(errorMessage, QCoreApplication::translate("RunFile", "The scalar history does not match the Time column."));
                return false;
            }
        } else {
            const QVector<ArrayValue> values = run.arraySeries(info.nameKey());
            if (values.size() != run.times().size()) {
                setError(errorMessage, QCoreApplication::translate("RunFile", "The array history does not match the Time column."));
                return false;
            }
            if (!values.isEmpty()) {
                variable.dimensions = values.front().dimensions();
                variable.shape = values.front().shape();
                for (const ArrayValue &value : values) {
                    if (value.dimensions() != variable.dimensions || value.shape() != variable.shape
                        || elementCount(variable.shape) != static_cast<std::size_t>(value.values().size())) {
                        setError(errorMessage, QCoreApplication::translate("RunFile", "The array history has inconsistent dimensions."));
                        return false;
                    }
                }
                for (std::size_t linear = 0; linear < elementCount(variable.shape); ++linear) {
                    const QVector<std::size_t> indices = linearIndices(linear, variable.shape);
                    variable.indices.push_back(indices);
                    variable.headers.push_back(info.nameKey() + QStringLiteral("[") + sizeList(indices, true) + QStringLiteral("]"));
                }
            }
        }
        variables.push_back(std::move(variable));
    }
    return true;
}

QByteArray metadataXml(const SimulationRun &run, const QVector<VariableColumns> &variables)
{
    QByteArray output;
    QXmlStreamWriter writer(&output);
    writer.setAutoFormatting(true);
    writer.writeStartDocument();
    writer.writeStartElement(QStringLiteral("qds-run"));
    writer.writeAttribute(QStringLiteral("version"), QStringLiteral("1"));
    const SimulationSettings &settings = run.settings();
    writer.writeEmptyElement(QStringLiteral("simulation"));
    writer.writeAttribute(QStringLiteral("start"), number(settings.initialTime()));
    writer.writeAttribute(QStringLiteral("stop"), number(settings.finalTime()));
    writer.writeAttribute(QStringLiteral("dt"), number(settings.timeStep()));
    writer.writeAttribute(QStringLiteral("save-interval"), number(settings.savePeriod()));
    writer.writeAttribute(QStringLiteral("method"),
        settings.integrationMethod() == IntegrationMethod::RungeKutta4 ? QStringLiteral("rk4") : QStringLiteral("euler"));
    writer.writeAttribute(QStringLiteral("time-unit"), settings.timeUnit());
    writer.writeAttribute(QStringLiteral("save-per-time-step"), QString::number(settings.savePerTimeStep() ? 1 : 0));
    writer.writeEmptyElement(QStringLiteral("status"));
    writer.writeAttribute(QStringLiteral("value"), statusName(run.status()));
    writer.writeAttribute(QStringLiteral("model-definition-revision"), QString::number(run.modelDefinitionRevision()));
    if (run.endTime())
        writer.writeAttribute(QStringLiteral("end-time"), number(*run.endTime()));
    writer.writeStartElement(QStringLiteral("variables"));
    for (const VariableColumns &variable : variables) {
        writer.writeStartElement(QStringLiteral("variable"));
        writer.writeAttribute(QStringLiteral("display-name"), variable.info.displayName());
        writer.writeAttribute(QStringLiteral("name-key"), variable.info.nameKey());
        writer.writeAttribute(QStringLiteral("unit"), variable.info.unit());
        writer.writeAttribute(QStringLiteral("kind"), kindName(variable.info.kind()));
        if (variable.info.inputKind())
            writer.writeAttribute(QStringLiteral("input-kind"), inputKindName(*variable.info.inputKind()));
        writer.writeAttribute(QStringLiteral("array"), QString::number(variable.array ? 1 : 0));
        if (variable.array) {
            writer.writeAttribute(QStringLiteral("shape"), sizeList(variable.shape));
            for (const QString &dimension : variable.dimensions) {
                writer.writeEmptyElement(QStringLiteral("dim"));
                writer.writeAttribute(QStringLiteral("name"), dimension);
            }
        }
        for (int index = 0; index < variable.headers.size(); ++index) {
            writer.writeEmptyElement(QStringLiteral("column"));
            writer.writeAttribute(QStringLiteral("header"), variable.headers[index]);
            writer.writeAttribute(QStringLiteral("indices"), sizeList(variable.indices[index]));
        }
        writer.writeEndElement();
    }
    writer.writeEndElement();
    writer.writeStartElement(QStringLiteral("causes"));
    for (const RunVariableInfo &variable : run.variables()) {
        const QVector<QString> causes = run.causes(variable.nameKey());
        if (causes.isEmpty())
            continue;
        writer.writeStartElement(QStringLiteral("cause"));
        writer.writeAttribute(QStringLiteral("variable"), variable.nameKey());
        for (const QString &cause : causes) {
            writer.writeEmptyElement(QStringLiteral("ref"));
            writer.writeAttribute(QStringLiteral("name"), cause);
        }
        writer.writeEndElement();
    }
    writer.writeEndElement();
    writer.writeStartElement(QStringLiteral("literals"));
    for (const RunVariableInfo &variable : run.variables()) {
        const auto value = run.literalValue(variable.nameKey());
        if (!value)
            continue;
        writer.writeEmptyElement(QStringLiteral("literal"));
        writer.writeAttribute(QStringLiteral("name"), variable.nameKey());
        writer.writeAttribute(QStringLiteral("value"), number(*value));
    }
    writer.writeEndElement();
    writer.writeStartElement(QStringLiteral("lookup-choices"));
    for (const SimulationRunLookupChoice &choice : run.lookupChoices()) {
        writer.writeEmptyElement(QStringLiteral("choice"));
        writer.writeAttribute(QStringLiteral("lookup"), choice.lookupNameKey);
        writer.writeAttribute(QStringLiteral("lookup-name"), choice.lookupDisplayName);
        writer.writeAttribute(QStringLiteral("key"), choice.choiceKey);
        writer.writeAttribute(QStringLiteral("name"), choice.choiceDisplayName);
    }
    writer.writeEndElement();
    writer.writeStartElement(QStringLiteral("interactive-log"));
    for (const InteractiveEditEntry &entry : run.interactiveEditLog()) {
        writer.writeEmptyElement(QStringLiteral("entry"));
        writer.writeAttribute(QStringLiteral("step"), QString::number(entry.stepIndex));
        writer.writeAttribute(QStringLiteral("name"), entry.nameKey);
        writer.writeAttribute(QStringLiteral("previous"), number(entry.previousValue));
        writer.writeAttribute(QStringLiteral("new"), number(entry.newValue));
        writer.writeAttribute(QStringLiteral("previous-held"), entry.previousHeld
            ? QStringLiteral("true") : QStringLiteral("false"));
        writer.writeAttribute(QStringLiteral("held"), entry.newHeld
            ? QStringLiteral("true") : QStringLiteral("false"));
    }
    writer.writeEndElement();
    writer.writeStartElement(QStringLiteral("issues"));
    for (const ModelIssue &issue : run.issues()) {
        writer.writeStartElement(QStringLiteral("issue"));
        writer.writeAttribute(QStringLiteral("element"), issue.elementNameKey);
        writer.writeAttribute(QStringLiteral("severity"), severityName(issue.severity));
        writer.writeAttribute(QStringLiteral("code"), issue.code);
        writer.writeAttribute(QStringLiteral("symbol"), issue.symbolName);
        writer.writeAttribute(QStringLiteral("span-begin"), QString::number(issue.span.begin));
        writer.writeAttribute(QStringLiteral("span-end"), QString::number(issue.span.end));
        writer.writeCharacters(issue.message);
        writer.writeEndElement();
    }
    writer.writeEndElement();
    writer.writeEndElement();
    writer.writeEndDocument();
    return output;
}

QByteArray seriesCsv(const SimulationRun &run, const QVector<VariableColumns> &variables)
{
    QStringList headers {QStringLiteral("Time")};
    for (const VariableColumns &variable : variables)
        headers.append(variable.headers);
    QVector<QStringList> rows;
    for (int sample = 0; sample < run.times().size(); ++sample) {
        QStringList row {number(run.times()[sample])};
        for (const VariableColumns &variable : variables) {
            if (!variable.array) {
                row.push_back(number(run.series(variable.info.nameKey())[sample]));
            } else {
                const QVector<double> values = run.arraySeries(variable.info.nameKey())[sample].values();
                for (double value : values)
                    row.push_back(number(value));
            }
        }
        rows.push_back(std::move(row));
    }
    return writeCsv(headers, rows);
}

bool parseFlag(const QString &value, bool &result)
{
    if (value != QStringLiteral("0") && value != QStringLiteral("1"))
        return false;
    result = value == QStringLiteral("1");
    return true;
}

bool parseSimulation(const QXmlStreamAttributes &attributes, SimulationSettings &settings)
{
    bool startOk = false;
    bool stopOk = false;
    bool dtOk = false;
    bool saveOk = false;
    const double start = attributes.value(QStringLiteral("start")).toDouble(&startOk);
    const double stop = attributes.value(QStringLiteral("stop")).toDouble(&stopOk);
    const double dt = attributes.value(QStringLiteral("dt")).toDouble(&dtOk);
    const double save = attributes.value(QStringLiteral("save-interval")).toDouble(&saveOk);
    const QString method = attributes.value(QStringLiteral("method")).toString();
    IntegrationMethod integration = IntegrationMethod::Euler;
    if (method == QStringLiteral("rk4"))
        integration = IntegrationMethod::RungeKutta4;
    else if (method != QStringLiteral("euler"))
        return false;
    bool savePerTimeStep = false;
    if (!startOk || !stopOk || !dtOk || !saveOk
        || !parseFlag(attributes.value(QStringLiteral("save-per-time-step")).toString(), savePerTimeStep))
        return false;
    settings = SimulationSettings(start, stop, dt, save, integration,
        attributes.value(QStringLiteral("time-unit")).toString(), savePerTimeStep);
    return settings.isValid();
}

bool parseVariable(QXmlStreamReader &reader, SimulationRunVariableData &variable, QStringList &headers,
    QVector<QVector<std::size_t>> &indices, QVector<QString> &dimensions, QVector<std::size_t> &shape)
{
    const QXmlStreamAttributes attributes = reader.attributes();
    variable.displayName = attributes.value(QStringLiteral("display-name")).toString();
    variable.nameKey = attributes.value(QStringLiteral("name-key")).toString();
    variable.unit = attributes.value(QStringLiteral("unit")).toString();
    const auto kind = elementKind(attributes.value(QStringLiteral("kind")).toString());
    if (!kind || variable.nameKey.isEmpty())
        return false;
    variable.kind = *kind;
    const QString inputKindText = attributes.value(QStringLiteral("input-kind")).toString();
    if (!inputKindText.isEmpty()) {
        const auto parsedInputKind = inputKind(inputKindText);
        if (!parsedInputKind)
            return false;
        variable.inputKind = *parsedInputKind;
    } else if (attributes.value(QStringLiteral("literal")).toString() == QStringLiteral("1")) {
        variable.inputKind = ScalarLiteralTargetKind::LiteralVariable;
    }
    if (!parseFlag(attributes.value(QStringLiteral("array")).toString(), variable.array))
        return false;
    const auto parsedShape = parseSizeList(attributes.value(QStringLiteral("shape")).toString());
    if (!parsedShape)
        return false;
    shape = *parsedShape;
    while (reader.readNext() != QXmlStreamReader::Invalid) {
        if (reader.isEndElement() && reader.name() == QStringLiteral("variable"))
            return variable.array ? dimensions.size() == shape.size() : headers.size() == 1;
        if (!reader.isStartElement())
            continue;
        if (reader.name() == QStringLiteral("dim")) {
            dimensions.push_back(reader.attributes().value(QStringLiteral("name")).toString());
            reader.skipCurrentElement();
            continue;
        }
        if (reader.name() != QStringLiteral("column"))
            return false;
        const auto parsedIndices = parseSizeList(reader.attributes().value(QStringLiteral("indices")).toString());
        if (!parsedIndices)
            return false;
        headers.push_back(reader.attributes().value(QStringLiteral("header")).toString());
        indices.push_back(*parsedIndices);
        reader.skipCurrentElement();
    }
    return false;
}

bool parseMetadata(const QByteArray &xml, SimulationRunData &data, QStringList &headers,
    QVector<QVector<QVector<std::size_t>>> &columnIndices, QVector<QVector<QString>> &arrayDimensions,
    QVector<QVector<std::size_t>> &arrayShapes)
{
    QXmlStreamReader reader(xml);
    bool foundRoot = false;
    bool foundSimulation = false;
    bool foundStatus = false;
    while (!reader.atEnd()) {
        reader.readNext();
        if (!reader.isStartElement())
            continue;
        if (reader.name() == QStringLiteral("qds-run")) {
            foundRoot = reader.attributes().value(QStringLiteral("version")).toString() == QStringLiteral("1");
            continue;
        }
        if (reader.name() == QStringLiteral("simulation")) {
            foundSimulation = parseSimulation(reader.attributes(), data.settings);
            if (!foundSimulation)
                return false;
            reader.skipCurrentElement();
        } else if (reader.name() == QStringLiteral("status")) {
            const auto status = runStatus(reader.attributes().value(QStringLiteral("value")).toString());
            bool revisionOk = false;
            data.modelDefinitionRevision = reader.attributes().value(QStringLiteral("model-definition-revision")).toULongLong(&revisionOk);
            if (!status || !revisionOk)
                return false;
            data.status = *status;
            const QString end = reader.attributes().value(QStringLiteral("end-time")).toString();
            if (!end.isEmpty()) {
                bool endOk = false;
                data.endTime = end.toDouble(&endOk);
                if (!endOk)
                    return false;
            }
            foundStatus = true;
            reader.skipCurrentElement();
        } else if (reader.name() == QStringLiteral("variables")) {
            while (reader.readNext() != QXmlStreamReader::Invalid) {
                if (reader.isEndElement() && reader.name() == QStringLiteral("variables"))
                    break;
                if (!reader.isStartElement())
                    continue;
                if (reader.name() != QStringLiteral("variable"))
                    return false;
                SimulationRunVariableData variable;
                QStringList variableHeaders;
                QVector<QVector<std::size_t>> indices;
                QVector<QString> dimensions;
                QVector<std::size_t> shape;
                if (!parseVariable(reader, variable, variableHeaders, indices, dimensions, shape))
                    return false;
                if (variable.array && ((!shape.isEmpty()
                            && elementCount(shape) != static_cast<std::size_t>(variableHeaders.size()))
                        || (shape.isEmpty() && !variableHeaders.isEmpty())))
                    return false;
                data.variables.push_back(std::move(variable));
                headers.append(variableHeaders);
                columnIndices.append(indices);
                arrayDimensions.append(dimensions);
                arrayShapes.append(shape);
            }
        } else if (reader.name() == QStringLiteral("causes")) {
            while (reader.readNext() != QXmlStreamReader::Invalid) {
                if (reader.isEndElement() && reader.name() == QStringLiteral("causes"))
                    break;
                if (!reader.isStartElement() || reader.name() != QStringLiteral("cause"))
                    continue;
                const QString variable = reader.attributes().value(QStringLiteral("variable")).toString();
                QVector<QString> causes;
                while (reader.readNext() != QXmlStreamReader::Invalid) {
                    if (reader.isEndElement() && reader.name() == QStringLiteral("cause"))
                        break;
                    if (reader.isStartElement() && reader.name() == QStringLiteral("ref")) {
                        causes.push_back(reader.attributes().value(QStringLiteral("name")).toString());
                        reader.skipCurrentElement();
                    }
                }
                if (variable.isEmpty())
                    return false;
                data.causes.insert(variable, causes);
            }
        } else if (reader.name() == QStringLiteral("literals")) {
            while (reader.readNext() != QXmlStreamReader::Invalid) {
                if (reader.isEndElement() && reader.name() == QStringLiteral("literals"))
                    break;
                if (!reader.isStartElement() || reader.name() != QStringLiteral("literal"))
                    continue;
                bool valid = false;
                const auto value = parseNumber(reader.attributes().value(QStringLiteral("value")).toString(), valid);
                if (!valid || !value || isMissingValue(*value))
                    return false;
                data.literalValues.insert(reader.attributes().value(QStringLiteral("name")).toString(), *value);
                reader.skipCurrentElement();
            }
        } else if (reader.name() == QStringLiteral("lookup-choices")) {
            while (reader.readNext() != QXmlStreamReader::Invalid) {
                if (reader.isEndElement() && reader.name() == QStringLiteral("lookup-choices"))
                    break;
                if (!reader.isStartElement() || reader.name() != QStringLiteral("choice"))
                    continue;
                const QXmlStreamAttributes attributes = reader.attributes();
                SimulationRunLookupChoice choice;
                choice.lookupNameKey = attributes.value(QStringLiteral("lookup")).toString();
                choice.lookupDisplayName = attributes.value(QStringLiteral("lookup-name")).toString();
                choice.choiceKey = attributes.value(QStringLiteral("key")).toString();
                choice.choiceDisplayName = attributes.value(QStringLiteral("name")).toString();
                if (choice.lookupNameKey.isEmpty() || choice.lookupDisplayName.isEmpty()
                    || choice.choiceKey.isEmpty() || choice.choiceDisplayName.isEmpty())
                    return false;
                data.lookupChoices.push_back(std::move(choice));
                reader.skipCurrentElement();
            }
        } else if (reader.name() == QStringLiteral("interactive-log")) {
            while (reader.readNext() != QXmlStreamReader::Invalid) {
                if (reader.isEndElement() && reader.name() == QStringLiteral("interactive-log"))
                    break;
                if (!reader.isStartElement() || reader.name() != QStringLiteral("entry"))
                    continue;
                const QXmlStreamAttributes attributes = reader.attributes();
                bool stepOk = false;
                bool previousOk = false;
                bool newOk = false;
                InteractiveEditEntry entry;
                entry.stepIndex = attributes.value(QStringLiteral("step")).toULongLong(&stepOk);
                entry.nameKey = attributes.value(QStringLiteral("name")).toString();
                const auto previous = parseNumber(attributes.value(QStringLiteral("previous")).toString(), previousOk);
                const auto value = parseNumber(attributes.value(QStringLiteral("new")).toString(), newOk);
                if (!stepOk || !previous || !value || !previousOk || !newOk)
                    return false;
                entry.previousValue = *previous;
                entry.newValue = *value;
                const QString previousHeld = attributes.value(QStringLiteral("previous-held")).toString();
                const QString newHeld = attributes.value(QStringLiteral("held")).toString();
                if ((!previousHeld.isEmpty() && previousHeld != QStringLiteral("true")
                        && previousHeld != QStringLiteral("false"))
                    || (!newHeld.isEmpty() && newHeld != QStringLiteral("true")
                        && newHeld != QStringLiteral("false")))
                    return false;
                entry.previousHeld = previousHeld == QStringLiteral("true");
                entry.newHeld = newHeld == QStringLiteral("true");
                data.interactiveEditLog.push_back(std::move(entry));
                reader.skipCurrentElement();
            }
        } else if (reader.name() == QStringLiteral("issues")) {
            while (reader.readNext() != QXmlStreamReader::Invalid) {
                if (reader.isEndElement() && reader.name() == QStringLiteral("issues"))
                    break;
                if (!reader.isStartElement() || reader.name() != QStringLiteral("issue"))
                    continue;
                const QXmlStreamAttributes attributes = reader.attributes();
                const auto severity = issueSeverity(attributes.value(QStringLiteral("severity")).toString());
                bool beginOk = false;
                bool endOk = false;
                const int begin = attributes.value(QStringLiteral("span-begin")).toInt(&beginOk);
                const int end = attributes.value(QStringLiteral("span-end")).toInt(&endOk);
                if (!severity || !beginOk || !endOk)
                    return false;
                ModelIssue issue;
                issue.elementNameKey = attributes.value(QStringLiteral("element")).toString();
                issue.severity = *severity;
                issue.code = attributes.value(QStringLiteral("code")).toString();
                issue.symbolName = attributes.value(QStringLiteral("symbol")).toString();
                issue.span = {begin, end};
                issue.message = reader.readElementText();
                data.issues.push_back(std::move(issue));
            }
        } else {
            reader.skipCurrentElement();
        }
    }
    return !reader.hasError() && foundRoot && foundSimulation && foundStatus;
}

} // namespace

QString RunFile::encodedFileName(const QString &runName)
{
    const QByteArray utf8 = runName.trimmed().toUtf8();
    if (utf8.isEmpty())
        return {};
    QByteArray encoded;
    const char *hex = "0123456789ABCDEF";
    for (unsigned char value : utf8) {
        const bool plain = (value >= 'a' && value <= 'z') || (value >= 'A' && value <= 'Z')
            || (value >= '0' && value <= '9') || value == '-' || value == '_';
        if (plain) {
            encoded.append(static_cast<char>(value));
        } else {
            encoded.append('%');
            encoded.append(hex[value >> 4]);
            encoded.append(hex[value & 15]);
        }
    }
    const QString upper = QString::fromLatin1(encoded).toUpper();
    const QSet<QString> reserved {QStringLiteral("CON"), QStringLiteral("PRN"), QStringLiteral("AUX"), QStringLiteral("NUL"),
        QStringLiteral("COM1"), QStringLiteral("COM2"), QStringLiteral("COM3"), QStringLiteral("COM4"), QStringLiteral("COM5"),
        QStringLiteral("COM6"), QStringLiteral("COM7"), QStringLiteral("COM8"), QStringLiteral("COM9"), QStringLiteral("LPT1"),
        QStringLiteral("LPT2"), QStringLiteral("LPT3"), QStringLiteral("LPT4"), QStringLiteral("LPT5"), QStringLiteral("LPT6"),
        QStringLiteral("LPT7"), QStringLiteral("LPT8"), QStringLiteral("LPT9")};
    if (reserved.contains(upper))
        encoded = "%" + QByteArray::number(static_cast<quint8>(encoded[0]), 16).toUpper() + encoded.mid(1);
    return QString::fromLatin1(encoded) + QStringLiteral(".qdsrun");
}

std::optional<QString> RunFile::decodedRunName(const QString &fileName)
{
    QString base = QFileInfo(fileName).completeBaseName();
    QByteArray encoded = base.toLatin1();
    QByteArray decoded;
    for (int index = 0; index < encoded.size(); ++index) {
        if (encoded[index] != '%') {
            const char value = encoded[index];
            const bool plain = (value >= 'a' && value <= 'z') || (value >= 'A' && value <= 'Z')
                || (value >= '0' && value <= '9') || value == '-' || value == '_';
            if (!plain)
                return std::nullopt;
            decoded.append(value);
            continue;
        }
        if (index + 2 >= encoded.size())
            return std::nullopt;
        bool ok = false;
        const int value = encoded.mid(index + 1, 2).toInt(&ok, 16);
        if (!ok)
            return std::nullopt;
        decoded.append(static_cast<char>(value));
        index += 2;
    }
    const auto text = detail::decodeUtf8(decoded);
    if (!text || text->trimmed().isEmpty())
        return std::nullopt;
    return *text;
}

bool RunFile::write(const QString &fileName, const SimulationRun &run, QString *errorMessage)
{
    QVector<VariableColumns> variables;
    if (!makeColumns(run, variables, errorMessage))
        return false;
    const QVector<detail::ZipArchiveEntry> entries {
        {QStringLiteral("metadata.xml"), metadataXml(run, variables), false},
        {QStringLiteral("series.csv"), seriesCsv(run, variables), false}};
    const QByteArray archive = detail::writeZipEntries(entries, errorMessage);
    if (archive.isEmpty())
        return false;
    if (!QDir().mkpath(QFileInfo(fileName).absolutePath())) {
        setError(errorMessage, QCoreApplication::translate("RunFile", "Could not create the Run file directory."));
        return false;
    }
    QSaveFile file(fileName);
    if (!file.open(QIODevice::WriteOnly)) {
        setError(errorMessage, QCoreApplication::translate("RunFile", "Could not open the Run file for writing: %1").arg(file.errorString()));
        return false;
    }
    if (file.write(archive) != archive.size() || !file.commit()) {
        setError(errorMessage, QCoreApplication::translate("RunFile", "Could not write the Run file: %1").arg(file.errorString()));
        return false;
    }
    return true;
}

std::optional<SimulationRun> RunFile::read(const QString &fileName, QString *errorMessage)
{
    QFile file(fileName);
    if (!file.open(QIODevice::ReadOnly)) {
        setError(errorMessage, QCoreApplication::translate("RunFile", "Could not open the Run file: %1").arg(file.errorString()));
        return std::nullopt;
    }
    QHash<QString, QByteArray> entries;
    if (!detail::readZipEntries(file.readAll(), {QStringLiteral("metadata.xml"), QStringLiteral("series.csv")},
            true, entries, errorMessage)) {
        return std::nullopt;
    }
    SimulationRunData data;
    QStringList headers;
    QVector<QVector<QVector<std::size_t>>> indices;
    QVector<QVector<QString>> arrayDimensions;
    QVector<QVector<std::size_t>> arrayShapes;
    if (!parseMetadata(entries.value(QStringLiteral("metadata.xml")), data, headers, indices,
            arrayDimensions, arrayShapes)) {
        setError(errorMessage, QCoreApplication::translate("RunFile", "The Run metadata is invalid."));
        return std::nullopt;
    }
    const auto csvText = detail::decodeUtf8(entries.value(QStringLiteral("series.csv")));
    const auto rows = csvText ? parseCsv(*csvText) : std::nullopt;
    if (!rows) {
        setError(errorMessage, QCoreApplication::translate("RunFile", "The Run CSV data is invalid."));
        return std::nullopt;
    }
    if (rows->isEmpty() || rows->front().size() != headers.size() + 1
        || rows->front().front() != QStringLiteral("Time")) {
        setError(errorMessage, QCoreApplication::translate("RunFile", "The Run CSV columns do not match the metadata."));
        return std::nullopt;
    }
    for (int row = 1; row < rows->size(); ++row) {
        bool valid = false;
        const auto time = parseNumber(rows->at(row)[0], valid);
        if (!valid || !time || isMissingValue(*time)) {
            setError(errorMessage, QCoreApplication::translate("RunFile", "The Run Time column is invalid."));
            return std::nullopt;
        }
        data.times.push_back(*time);
    }
    int header = 0;
    int variableIndex = 0;
    for (SimulationRunVariableData &variable : data.variables) {
        const int columns = indices[variableIndex].size();
        const QVector<QVector<std::size_t>> mapping = indices[variableIndex];
        if (!variable.array && columns != 1) {
            setError(errorMessage, QCoreApplication::translate("RunFile", "The Run scalar column mapping is invalid."));
            return std::nullopt;
        }
        const QVector<QString> dimensions = arrayDimensions[variableIndex];
        const QVector<std::size_t> shape = arrayShapes[variableIndex];
        if (variable.array) {
            QSet<QString> uniqueIndices;
            for (const QVector<std::size_t> &index : mapping) {
                if (index.size() != shape.size()) {
                    setError(errorMessage, QCoreApplication::translate("RunFile", "The Run array column mapping is invalid."));
                    return std::nullopt;
                }
                for (int dimension = 0; dimension < shape.size(); ++dimension) {
                    if (index[dimension] >= shape[dimension]) {
                        setError(errorMessage, QCoreApplication::translate("RunFile", "The Run array column mapping is invalid."));
                        return std::nullopt;
                    }
                }
                if (uniqueIndices.contains(sizeList(index))) {
                    setError(errorMessage, QCoreApplication::translate("RunFile", "The Run array column mapping is invalid."));
                    return std::nullopt;
                }
                uniqueIndices.insert(sizeList(index));
            }
        }
        for (int column = 0; column < columns; ++column) {
            if (rows->front()[header + column + 1] != headers[header + column]) {
                setError(errorMessage, QCoreApplication::translate("RunFile", "The Run CSV columns do not match the metadata."));
                return std::nullopt;
            }
        }
        for (int row = 1; row < rows->size(); ++row) {
            QVector<double> values(variable.array ? static_cast<int>(elementCount(shape)) : 1, 0.0);
            for (int column = 0; column < columns; ++column) {
                bool valid = false;
                const auto value = parseNumber(rows->at(row)[header + column + 1], valid);
                if (!valid || !value) {
                    setError(errorMessage, QCoreApplication::translate("RunFile", "The Run CSV data contains an invalid number."));
                    return std::nullopt;
                }
                if (variable.array)
                    values[static_cast<int>(linearIndex(mapping[column], shape))] = *value;
                else
                    values[0] = *value;
            }
            if (variable.array)
                variable.arrayValues.push_back(ArrayValue(dimensions, shape, values));
            else
                variable.scalar.push_back(values.front());
        }
        header += columns;
        ++variableIndex;
    }
    const QString name = decodedRunName(QFileInfo(fileName).fileName()).value_or(QFileInfo(fileName).completeBaseName());
    data.name = name;
    const auto restored = SimulationRun::fromData(std::move(data));
    if (!restored)
        setError(errorMessage, QCoreApplication::translate("RunFile", "The Run data is inconsistent."));
    return restored;
}

QVector<RunFileDiscovery> RunFile::scan(const QString &directory, QString *errorMessage)
{
    QVector<RunFileDiscovery> result;
    const QFileInfo directoryInfo(directory);
    if (!directoryInfo.exists())
        return result;
    if (!directoryInfo.isDir()) {
        setError(errorMessage, QCoreApplication::translate("RunFile", "The Run directory path is not a directory."));
        return result;
    }
    QDirIterator iterator(directory, {QStringLiteral("*.qdsrun")}, QDir::Files | QDir::NoSymLinks);
    while (iterator.hasNext()) {
        const QString path = iterator.next();
        QFile file(path);
        RunFileDiscovery entry;
        entry.filePath = QFileInfo(path).absoluteFilePath();
        const auto decodedName = decodedRunName(QFileInfo(path).fileName());
        entry.suggestedName = decodedName.value_or(QFileInfo(path).completeBaseName());
        if (!decodedName)
            entry.diagnostic = QCoreApplication::translate("RunFile", "The Run file name is not a valid encoded Run name.");
        if (!file.open(QIODevice::ReadOnly)) {
            entry.diagnostic = file.errorString();
        } else {
            entry.contentHash = QCryptographicHash::hash(file.readAll(), QCryptographicHash::Sha256).toHex();
            if (file.error() != QFileDevice::NoError)
                entry.diagnostic = file.errorString();
        }
        result.push_back(std::move(entry));
    }
    std::sort(result.begin(), result.end(), [](const RunFileDiscovery &left, const RunFileDiscovery &right) {
        return left.filePath.compare(right.filePath, Qt::CaseInsensitive) < 0;
    });
    return result;
}

} // namespace qds::io
