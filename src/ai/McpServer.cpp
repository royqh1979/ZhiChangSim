#include "McpServer.h"

#include <AppVersion.h>

#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>

namespace qds::ai {
namespace {

QJsonObject serverInfo()
{
    return {{QStringLiteral("name"), QStringLiteral("zhichangsim-ai")},
        {QStringLiteral("version"), QStringLiteral(QDS_APPLICATION_VERSION)}};
}

QString requestKey(const QJsonValue &id)
{
    return id.toVariant().toString();
}

QJsonObject emptySchema()
{
    return {{QStringLiteral("$schema"), QStringLiteral("https://json-schema.org/draft/2020-12/schema")},
        {QStringLiteral("type"), QStringLiteral("object")}};
}

} // namespace

McpServer::McpServer(const QString &workspaceRoot, QObject *parent)
    : QObject(parent)
    , m_documents(workspaceRoot)
{
}

bool McpServer::isModern(const QJsonObject &request) const
{
    if (m_era != Era::Unknown)
        return m_era == Era::Modern;
    const QJsonObject params = request.value(QStringLiteral("params")).toObject();
    const QJsonObject meta = params.value(QStringLiteral("_meta")).toObject();
    return meta.value(QStringLiteral("io.modelcontextprotocol/protocolVersion")).toString()
        == QStringLiteral("2026-07-28");
}

void McpServer::handleLine(const QByteArray &line)
{
    if (line.size() > 1024 * 1024) {
        writeError(QJsonValue::Null, -32600, QStringLiteral("Request frame exceeds 1 MiB."));
        return;
    }
    QJsonParseError parseError;
    const QJsonDocument document = QJsonDocument::fromJson(line, &parseError);
    if (parseError.error != QJsonParseError::NoError || !document.isObject()) {
        writeError(QJsonValue::Null, -32700, QStringLiteral("Malformed JSON-RPC request."));
        return;
    }
    handleRequest(document.object());
}

void McpServer::handleRequest(const QJsonObject &request)
{
    const QJsonValue id = request.value(QStringLiteral("id"));
    const QString method = request.value(QStringLiteral("method")).toString();
    const QJsonObject params = request.value(QStringLiteral("params")).toObject();
    if (method == QStringLiteral("notifications/initialized"))
        return;
    if (method == QStringLiteral("notifications/cancelled")) {
        const QString key = requestKey(params.value(QStringLiteral("requestId")));
        m_cancelledRequests.insert(key);
        m_documents.cancelRun(m_runRequests.value(key));
        return;
    }
    if (method == QStringLiteral("server/discover")) {
        m_era = Era::Modern;
        writeResult(id, {{QStringLiteral("resultType"), QStringLiteral("complete")},
            {QStringLiteral("protocolVersions"), QJsonArray {QStringLiteral("2026-07-28"), QStringLiteral("2025-11-25")}},
            {QStringLiteral("capabilities"), QJsonObject {{QStringLiteral("tools"), QJsonObject {}}}},
            {QStringLiteral("serverInfo"), serverInfo()}, {QStringLiteral("ttlMs"), 0},
            {QStringLiteral("cacheScope"), QStringLiteral("private")}});
        return;
    }
    if (method == QStringLiteral("initialize")) {
        m_era = Era::Legacy;
        writeResult(id, {{QStringLiteral("protocolVersion"), QStringLiteral("2025-11-25")},
            {QStringLiteral("capabilities"), QJsonObject {{QStringLiteral("tools"), QJsonObject {}}}},
            {QStringLiteral("serverInfo"), serverInfo()}});
        return;
    }
    if (method == QStringLiteral("tools/list")) {
        QJsonObject result {{QStringLiteral("tools"), tools()}};
        if (isModern(request)) {
            result.insert(QStringLiteral("resultType"), QStringLiteral("complete"));
            result.insert(QStringLiteral("ttlMs"), 0);
            result.insert(QStringLiteral("cacheScope"), QStringLiteral("private"));
        }
        writeResult(id, result);
        return;
    }
    if (method == QStringLiteral("tools/call")) {
        const QString name = params.value(QStringLiteral("name")).toString();
        const QJsonObject arguments = params.value(QStringLiteral("arguments")).toObject();
        const QString key = requestKey(id);
        if ((name == QStringLiteral("zhichangsim.run_simulation")
            || name == QStringLiteral("zhichangsim.run_monte_carlo")
            || name == QStringLiteral("zhichangsim.run_sensitivity")) && !id.isUndefined()) {
            m_runRequests.insert(key, arguments.value(QStringLiteral("documentId")).toString());
        }
        const AiToolResult result = m_documents.call(name, arguments);
        if (m_cancelledRequests.remove(key)) {
            m_runRequests.remove(key);
            return;
        }
        m_runRequests.remove(key);
        const QString text = QString::fromUtf8(QJsonDocument(result.data).toJson(QJsonDocument::Compact));
        QJsonObject response {{QStringLiteral("content"), QJsonArray {QJsonObject {
            {QStringLiteral("type"), QStringLiteral("text")}, {QStringLiteral("text"), text}}}},
            {QStringLiteral("structuredContent"), result.data}, {QStringLiteral("isError"), !result.succeeded()}};
        if (isModern(request))
            response.insert(QStringLiteral("resultType"), QStringLiteral("complete"));
        writeResult(id, response);
        return;
    }
    if (!id.isUndefined())
        writeError(id, -32601, QStringLiteral("Unknown method: %1").arg(method));
}

QJsonArray McpServer::tools() const
{
    const QStringList names {
        QStringLiteral("zhichangsim.list_help_topics"), QStringLiteral("zhichangsim.get_help"),
        QStringLiteral("zhichangsim.create_document"), QStringLiteral("zhichangsim.open_document"),
        QStringLiteral("zhichangsim.describe_document"), QStringLiteral("zhichangsim.list_elements"),
        QStringLiteral("zhichangsim.get_element"), QStringLiteral("zhichangsim.edit_document"),
        QStringLiteral("zhichangsim.validate_document"), QStringLiteral("zhichangsim.save_document"),
        QStringLiteral("zhichangsim.close_document"), QStringLiteral("zhichangsim.run_simulation"),
        QStringLiteral("zhichangsim.list_runs"), QStringLiteral("zhichangsim.describe_run"),
        QStringLiteral("zhichangsim.get_run_series"), QStringLiteral("zhichangsim.delete_run"),
        QStringLiteral("zhichangsim.run_monte_carlo"), QStringLiteral("zhichangsim.describe_monte_carlo"),
        QStringLiteral("zhichangsim.get_monte_carlo_cases"), QStringLiteral("zhichangsim.delete_monte_carlo"),
        QStringLiteral("zhichangsim.run_sensitivity"), QStringLiteral("zhichangsim.describe_sensitivity"),
        QStringLiteral("zhichangsim.delete_sensitivity"), QStringLiteral("zhichangsim.analyze_causes"),
        QStringLiteral("zhichangsim.analyze_causal_chain"), QStringLiteral("zhichangsim.analyze_loops"),
        QStringLiteral("zhichangsim.check_units"), QStringLiteral("zhichangsim.render_model_image")};
    QJsonArray result;
    for (const QString &name : names) {
        const bool helpTool = name == QStringLiteral("zhichangsim.list_help_topics")
            || name == QStringLiteral("zhichangsim.get_help");
        result.push_back(QJsonObject {{QStringLiteral("name"), name}, {QStringLiteral("title"), name},
            {QStringLiteral("description"), helpTool
                ? QStringLiteral("Discover and read versioned ZhiChangSim modeling Help topics.")
                : QStringLiteral("ZhiChangSim native QDS document editing tool.")},
            {QStringLiteral("inputSchema"), emptySchema()}, {QStringLiteral("outputSchema"), emptySchema()}});
    }
    return result;
}

void McpServer::writeResult(const QJsonValue &id, const QJsonObject &result)
{
    writeMessage({{QStringLiteral("jsonrpc"), QStringLiteral("2.0")}, {QStringLiteral("id"), id},
        {QStringLiteral("result"), result}});
}

void McpServer::writeError(const QJsonValue &id, int code, const QString &message)
{
    writeMessage({{QStringLiteral("jsonrpc"), QStringLiteral("2.0")}, {QStringLiteral("id"), id},
        {QStringLiteral("error"), QJsonObject {{QStringLiteral("code"), code}, {QStringLiteral("message"), message}}}});
}

void McpServer::writeMessage(const QJsonObject &message)
{
    QFile output;
    if (!output.open(stdout, QIODevice::WriteOnly))
        return;
    output.write(QJsonDocument(message).toJson(QJsonDocument::Compact));
    output.write("\n");
    output.flush();
}

} // namespace qds::ai
