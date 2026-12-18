#include "AiToolRegistry.h"

#include <QFile>
#include <QJsonDocument>
#include <QJsonValue>
#include <QSet>

namespace {

const QString schemaDialect = QStringLiteral("https://json-schema.org/draft/2020-12/schema");

QJsonObject readObject(const QString &path, bool *ok)
{
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly)) {
        *ok = false;
        return {};
    }
    QJsonParseError error;
    const QJsonDocument document = QJsonDocument::fromJson(file.readAll(), &error);
    *ok = error.error == QJsonParseError::NoError && document.isObject();
    return document.object();
}

} // namespace

void initializeSchemaResources()
{
    Q_INIT_RESOURCE(ai_schemas);
}

namespace qds::ai {

AiToolRegistry::AiToolRegistry()
{
    initializeSchemaResources();
    m_valid = load();
}

QStringList AiToolRegistry::toolNames() const
{
    QStringList result;
    for (const QJsonValue &tool : m_tools)
        result.push_back(tool.toObject().value(QStringLiteral("name")).toString());
    return result;
}

bool AiToolRegistry::collectDefinitions(const QJsonValue &value, const QJsonObject &available,
    QJsonObject *used, QSet<QString> *visiting)
{
    if (value.isArray()) {
        for (const QJsonValue &item : value.toArray()) {
            if (!collectDefinitions(item, available, used, visiting))
                return false;
        }
        return true;
    }
    if (!value.isObject())
        return true;
    const QJsonObject object = value.toObject();
    const QString reference = object.value(QStringLiteral("$ref")).toString();
    if (reference.startsWith(QStringLiteral("#/$defs/"))) {
        const QString name = reference.mid(QStringLiteral("#/$defs/").size());
        if (!available.contains(name)) {
            m_errorString = QStringLiteral("Unknown shared Schema definition: %1").arg(name);
            return false;
        }
        if (!used->contains(name)) {
            if (visiting->contains(name)) {
                m_errorString = QStringLiteral("Cyclic Schema definition loading: %1").arg(name);
                return false;
            }
            visiting->insert(name);
            const QJsonValue definition = available.value(name);
            used->insert(name, definition);
            if (!collectDefinitions(definition, available, used, visiting))
                return false;
            visiting->remove(name);
        }
    } else if (!reference.isEmpty()) {
        m_errorString = QStringLiteral("Unsupported external Schema reference: %1").arg(reference);
        return false;
    }
    for (auto it = object.constBegin(); it != object.constEnd(); ++it) {
        if (it.key() == QStringLiteral("$ref"))
            continue;
        if (!collectDefinitions(it.value(), available, used, visiting))
            return false;
    }
    return true;
}

bool AiToolRegistry::attachDefinitions(QJsonObject *schema)
{
    QJsonObject used;
    QSet<QString> visiting;
    if (!collectDefinitions(*schema, m_commonDefinitions, &used, &visiting))
        return false;
    schema->insert(QStringLiteral("$schema"), schemaDialect);
    if (!used.isEmpty())
        schema->insert(QStringLiteral("$defs"), used);
    return true;
}

bool AiToolRegistry::loadSchemas(const QString &path, QJsonObject *input, QJsonObject *output)
{
    bool ok = false;
    const QJsonObject file = readObject(QStringLiteral(":/ai-schemas/tools/") + path, &ok);
    if (!ok || !file.value(QStringLiteral("input")).isObject() || !file.value(QStringLiteral("output")).isObject()) {
        m_errorString = QStringLiteral("Unable to load input/output Schemas from %1").arg(path);
        return false;
    }
    ++m_resourceReadCount;
    *input = file.value(QStringLiteral("input")).toObject();
    *output = file.value(QStringLiteral("output")).toObject();
    return attachDefinitions(input) && attachDefinitions(output);
}

bool AiToolRegistry::load()
{
    bool ok = false;
    const QJsonObject common = readObject(QStringLiteral(":/ai-schemas/common.json"), &ok);
    if (!ok || !common.value(QStringLiteral("$defs")).isObject()) {
        m_errorString = QStringLiteral("The shared AI Schema definitions are unavailable.");
        return false;
    }
    ++m_resourceReadCount;
    m_commonDefinitions = common.value(QStringLiteral("$defs")).toObject();
    const QJsonObject index = readObject(QStringLiteral(":/ai-schemas/tools.json"), &ok);
    const QJsonArray tools = index.value(QStringLiteral("tools")).toArray();
    if (!ok || tools.isEmpty()) {
        m_errorString = QStringLiteral("The AI tool registry is unavailable or empty.");
        return false;
    }
    ++m_resourceReadCount;
    QSet<QString> names;
    for (const QJsonValue &value : tools) {
        const QJsonObject entry = value.toObject();
        const QString name = entry.value(QStringLiteral("name")).toString();
        const QString title = entry.value(QStringLiteral("title")).toString();
        const QString description = entry.value(QStringLiteral("description")).toString();
        const QString path = entry.value(QStringLiteral("schema")).toString();
        if (name.isEmpty() || title.isEmpty() || description.isEmpty() || path.isEmpty() || names.contains(name)) {
            m_errorString = QStringLiteral("AI tool registry entries must be complete and uniquely named.");
            return false;
        }
        QJsonObject input;
        QJsonObject output;
        if (!loadSchemas(path, &input, &output))
            return false;
        if (input.value(QStringLiteral("type")).toString() != QStringLiteral("object")) {
            m_errorString = QStringLiteral("Tool input Schema must have object root: %1").arg(name);
            return false;
        }
        names.insert(name);
        m_tools.push_back(QJsonObject {{QStringLiteral("name"), name}, {QStringLiteral("title"), title},
            {QStringLiteral("description"), description}, {QStringLiteral("inputSchema"), input},
            {QStringLiteral("outputSchema"), output}});
    }
    return true;
}

} // namespace qds::ai
